package org.gvaconnect.glp;

import org.json.JSONArray;
import org.json.JSONObject;
import javax.net.ssl.*;
import java.io.*;
import java.net.*;
import java.security.*;
import java.security.cert.CertificateException;
import java.security.cert.X509Certificate;
import java.util.concurrent.*;
import java.util.concurrent.atomic.*;
import java.util.function.Consumer;
import static org.gvaconnect.glp.Wire.*;

/** One authenticated connection. The reader and heartbeat never wait for file I/O. */
public final class Session implements Closeable {
    public interface Handler {
        Packet serve(Packet request) throws Exception;
    }
    public static final class Rejected extends IOException {
        private static final long serialVersionUID = 1L;
        public final String code;
        public Rejected(String code) {
            super("Peer declined the file request");
            this.code = code;
        }
    }

    private final AtomicBoolean closed = new AtomicBoolean();
    private final AtomicBoolean serving = new AtomicBoolean();
    private final AtomicReference<CompletableFuture<Packet>> waiting = new AtomicReference<>();
    private final ExecutorService requests = Executors.newSingleThreadExecutor();
    private final ScheduledExecutorService clock = Executors.newSingleThreadScheduledExecutor();
    private final Socket socket = new Socket(Proxy.NO_PROXY);
    private final Runnable disconnected;
    private final Handler handler;
    private final Consumer<Remote> controls;
    private volatile Remote grant = Remote.NONE;
    private volatile boolean remote;
    private long stateId, actionId;
    private DataInputStream input;
    private DataOutputStream output;
    private long nextRequest, incoming;
    private volatile String expected;
    private volatile long ping, pong;
    private volatile boolean files;
    private volatile boolean authenticated;
    private volatile String disconnectReason = "Desktop disconnected";

    public String disconnectReason() { return disconnectReason; }

    public Session(Handler handler, Runnable disconnected) {
        this(handler, disconnected, null);
    }

    public Session(Handler handler, Runnable disconnected, Consumer<Remote> controls) {
        this.handler = handler;
        this.disconnected = disconnected;
        this.controls = controls;
    }

    public static String hex(byte[] bytes) {
        StringBuilder value = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) value.append(Character.forDigit((b >> 4) & 15, 16))
                                   .append(Character.forDigit(b & 15, 16));
        return value.toString();
    }

    public static String randomId() {
        byte[] bytes = new byte[32];
        new SecureRandom().nextBytes(bytes);
        return hex(bytes);
    }

    // GLP uses a single self-signed device leaf. Only the exact certificate
    // approved out of band is a trust anchor for this one connection.
    private static final class PinnedHost implements X509TrustManager {
        private final String pin;
        PinnedHost(String pin) { this.pin = pin; }

        public X509Certificate[] getAcceptedIssuers() { return new X509Certificate[0]; }
        public void checkClientTrusted(X509Certificate[] chain, String method) throws CertificateException {
            throw new CertificateException("Client connection only");
        }
        public void checkServerTrusted(X509Certificate[] chain, String method) throws CertificateException {
            try {
                if (chain == null || chain.length != 1 || chain[0] == null) throw new CertificateException();
                X509Certificate leaf = chain[0];
                leaf.checkValidity();
                boolean[] usage = leaf.getKeyUsage();
                if (leaf.getBasicConstraints() >= 0 || leaf.hasUnsupportedCriticalExtension()
                        || !leaf.getSubjectX500Principal().equals(leaf.getIssuerX500Principal())
                        || usage == null || usage.length == 0 || !usage[0]
                        || leaf.getExtendedKeyUsage() == null || !leaf.getExtendedKeyUsage().contains("1.3.6.1.5.5.7.3.1")
                        || !pin.equals(hex(MessageDigest.getInstance("SHA-256").digest(leaf.getEncoded()))))
                    throw new CertificateException();
                leaf.verify(leaf.getPublicKey());
            } catch (GeneralSecurityException e) {
                throw new CertificateException("Unrecognized desktop certificate");
            }
        }
    }

    public boolean supportsFiles() { return files && connected(); }

    public String connect(Endpoint peer, KeyManager[] keys, String name) throws Exception {
        try {
            check(!closed.get() && Endpoint.onLink(peer.address) && validName(name));
            SSLContext context = SSLContext.getInstance("TLSv1.3");
            context.init(keys, new TrustManager[]{new PinnedHost(peer.pin)}, new SecureRandom());
            socket.connect(new InetSocketAddress(peer.address, peer.port), 10000);
            socket.setTcpNoDelay(true);
            SSLSocket tls = (SSLSocket)context.getSocketFactory().createSocket(
                    socket, "gva-connect.local", peer.port, true);
            tls.setEnabledProtocols(new String[]{"TLSv1.3"});
            tls.setSoTimeout(10000);
            tls.startHandshake();
            check("TLSv1.3".equals(tls.getSession().getProtocol()) && tls.getSession().getLocalCertificates() != null);
            input = new DataInputStream(new BufferedInputStream(tls.getInputStream()));
            output = new DataOutputStream(new BufferedOutputStream(tls.getOutputStream()));
            String challenge = randomId();
            JSONArray offer = new JSONArray().put("heartbeat").put("files-v1");
            if (controls != null) offer.put("remote-v1");
            JSONObject hello = json("name", name, "capabilities", offer);
            if (!peer.token.isEmpty()) hello.put("token", peer.token);
            send(new Packet(peer.token.isEmpty() ? "AUTH" : "PAIR", challenge, hello, null));
            tls.setSoTimeout(65000);
            Packet accepted = read(input);
            check(accepted.type.equals("ACCEPT") && accepted.id.equals(challenge) && accepted.body.length() == 2);
            String title = text(accepted.body, "name");
            JSONArray agreed = accepted.body.getJSONArray("capabilities");
            check(validName(title) && agreed.length() >= 1 && agreed.length() <= offer.length()
                    && "heartbeat".equals(agreed.opt(0))
                    && (agreed.length() == 1 || "files-v1".equals(agreed.opt(1)))
                    && (agreed.length() < 3 || "remote-v1".equals(agreed.opt(2))));
            files = agreed.length() >= 2;
            remote = agreed.length() == 3;
            send(new Packet("ACK", challenge, json(), null));
            tls.setSoTimeout(25000);
            authenticated = true;
            new Thread(this::receive, "GLP reader").start();
            clock.scheduleWithFixedDelay(this::heartbeat, 0, 10, TimeUnit.SECONDS);
            return title;
        } catch (Exception e) {
            close();
            throw e;
        }
    }

    private static boolean validName(String value) {
        return value.length() <= 48 && value.matches("[^<>\\p{C}]+") && value.equals(value.trim());
    }

    private void heartbeat() {
        try {
            if (pong != ping || closed.get()) return;
            long sequence = ++ping;
            send(new Packet("PING", Long.toString(sequence), json(), null));
            clock.schedule(() -> {
                if (pong < sequence) end("Desktop heartbeat timed out. Check the network and reconnect.");
            }, 25, TimeUnit.SECONDS);
        } catch (IOException | RejectedExecutionException e) { close(); }
    }

    private synchronized void send(Packet packet) throws IOException {
        check(!closed.get());
        write(output, packet);
    }

    public boolean supportsRemote() { return remote && connected(); }

    public synchronized void action(Remote expectedGrant, String op, int x, int y, String text) throws IOException {
        if (!supportsRemote() || expectedGrant != grant) return;
        JSONObject payload = grant.payload(op, x, y, text);
        try {
            send(new Packet("REMOTE_ACTION", "a" + (++actionId), payload, null));
        } catch (IOException e) {
            end("Remote control connection lost.");
            throw e;
        }
    }

    private void receive() {
        int frames = 0;
        long window = System.nanoTime();
        try {
            while (!closed.get()) {
                Packet packet = read(input);
                if (System.nanoTime() - window >= 1_000_000_000L) {
                    window = System.nanoTime();
                    frames = 0;
                }
                check(++frames <= 8192);
                if ("PONG".equals(packet.type)) {
                    check(pong < ping && packet.id.equals(Long.toString(ping)) && packet.body.length() == 0);
                    pong = ping;
                    continue;
                }
                if (remote && packet.type.equals("REMOTE_STATE")) {
                    grant = Remote.parse(packet, ++stateId);
                    controls.accept(grant);
                    continue;
                }
                check(files && packet.type.startsWith("FILE_"));
                if (packet.type.equals("FILE_OK") || packet.type.equals("FILE_BLOCK") || packet.type.equals("FILE_ERROR")) {
                    CompletableFuture<Packet> pending = waiting.get();
                    check(pending != null && packet.id.equals(expected) && pending.complete(packet));
                } else {
                    check(packet.id.equals("f" + (++incoming)) && serving.compareAndSet(false, true));
                    requests.execute(() -> reply(packet));
                }
            }
        } catch (SocketTimeoutException e) {
            end("Desktop stopped responding. Check the network and reconnect.");
        } catch (EOFException | SocketException e) {
            end("The desktop closed the connection or the network changed.");
        } catch (Exception e) {
            end("Could not read a valid response from the desktop.");
        } finally { close(); }
    }

    private void reply(Packet request) {
        try {
            Packet answer;
            try {
                if (handler == null) throw new Rejected("NOT_SHARED");
                answer = handler.serve(request);
            } catch (Exception e) {
                String code = e instanceof Rejected ? ((Rejected)e).code : "INVALID";
                answer = new Packet("FILE_ERROR", request.id, json("code", code), null);
            }
            serving.set(false);
            send(answer);
        } catch (Exception e) { close(); }
    }

    public boolean connected() { return authenticated && !closed.get(); }

    Packet request(String type, JSONObject body, byte[] data) throws IOException {
        check(supportsFiles());
        CompletableFuture<Packet> result = new CompletableFuture<>();
        if (!waiting.compareAndSet(null, result)) throw new Rejected("BUSY");
        // Media3 interrupts its loader on seek, rotation and release. Once a
        // frame goes out, its matching reply must be consumed, even on cancel.
        // Keep the original deadline and restore the loader's interrupt flag.
        boolean interrupted = Thread.interrupted();
        try {
            expected = "f" + (++nextRequest);
            send(new Packet(type, expected, body, data));
            long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(30);
            Packet reply;
            for (;;) {
                long remaining = deadline - System.nanoTime();
                if (remaining <= 0) throw new TimeoutException();
                try {
                    reply = result.get(remaining, TimeUnit.NANOSECONDS);
                    break;
                } catch (InterruptedException e) {
                    interrupted = true;
                }
            }
            if (reply.type.equals("FILE_ERROR")) throw new Rejected(text(reply.body, "code"));
            check(type.equals("FILE_GET") == (reply.data != null));
            return reply;
        } catch (Rejected e) {
            throw e;
        } catch (Exception e) {
            end(e instanceof TimeoutException ? "Desktop file request timed out. Reconnect and retry."
                    : "File connection lost. Check the network and reconnect.");
            throw new IOException("File session ended");
        } finally {
            waiting.compareAndSet(result, null);
            if (interrupted) Thread.currentThread().interrupt();
        }
    }

    @Override public void close() { end("Desktop disconnected"); }

    private void end(String reason) {
        if (!closed.compareAndSet(false, true)) return;
        disconnectReason = reason;
        try { socket.close(); } catch (IOException ignored) {}
        CompletableFuture<Packet> pending = waiting.get();
        if (pending != null) pending.cancel(false);
        clock.shutdownNow();
        requests.shutdownNow();
        disconnected.run();
    }
}
