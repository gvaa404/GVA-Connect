import java.io.*;
import java.security.*;
import java.util.*;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.LinkedBlockingQueue;
import javax.net.ssl.*;
import org.gvaconnect.glp.*;
import static org.gvaconnect.glp.Wire.check;

public class Interop {
    // Synthetic, in-memory media only. Exercise the production Session's
    // inbound worker concurrently with the outbound Media3-style requests.
    private static final class ReverseStream implements Session.Handler {
        final CountDownLatch cancelled = new CountDownLatch(1);
        final String root = Session.randomId();
        volatile boolean shared;
        boolean open;

        public Wire.Packet serve(Wire.Packet p) throws Exception {
            if (!shared) throw new Session.Rejected("NOT_SHARED");
            var reply = Wire.json();
            switch (p.type) {
                case "FILE_LIST":
                    reply = Wire.json("root", root, "more", false, "entries", new org.json.JSONArray()
                            .put(Wire.json("name", "sample.mp4", "directory", false,
                                    "size", "5242880", "modified", "0")));
                    break;
                case "FILE_OPEN":
                    check(!open && root.equals(Wire.text(p.body, "root"))
                            && "sample.mp4".equals(Wire.text(p.body, "path"))
                            && "stream".equals(Wire.text(p.body, "mode")));
                    open = true;
                    reply = Wire.json("size", "5242880");
                    break;
                case "FILE_GET":
                    long at = Wire.number(p.body, "offset");
                    check(open && at < 5242880);
                    byte[] data = new byte[(int)Math.min(5242880 - at, Wire.BLOCK)];
                    Arrays.fill(data, (byte)at);
                    return new Wire.Packet("FILE_BLOCK", p.id, p.body, data);
                case "FILE_CANCEL":
                    check(open);
                    open = false;
                    cancelled.countDown();
                    break;
                default: throw new Session.Rejected("DENIED");
            }
            return new Wire.Packet("FILE_OK", p.id, reply, null);
        }
    }

    public static void main(String[] args) throws Exception {
        Vectors.verify();
        System.out.println("PASS shared wire vectors and paths");
        KeyStore store = KeyStore.getInstance("PKCS12");
        char[] password = System.getenv("GVA_TEST_PASSWORD").toCharArray();
        try (InputStream keys = new FileInputStream(args[1])) { store.load(keys, password); }
        KeyManagerFactory factory = KeyManagerFactory.getInstance(KeyManagerFactory.getDefaultAlgorithm());
        factory.init(store, password);
        String id = Session.hex(MessageDigest.getInstance("SHA-256").digest(store.getCertificate("client").getEncoded()));
        for (boolean wrongPin : new boolean[]{true, false}) {
            Process host = new ProcessBuilder(args[0]).start();
            ReverseStream reverse = new ReverseStream();
            var grants = new LinkedBlockingQueue<Remote>();
            Session session = new Session(reverse, () -> {}, grants::add);
            try {
                try (PrintWriter input = new PrintWriter(host.getOutputStream())) { input.println(id); }
                BufferedReader messages = new BufferedReader(new InputStreamReader(host.getInputStream()));
                String invite = messages.readLine();
                if (invite == null) throw new IOException("Qt host failed to start. Check loopback access.");
                Endpoint peer = Endpoint.pair(invite);
                if (wrongPin) {
                    try {
                        session.connect(Endpoint.pair(invite.replace(peer.pin, Session.randomId())),
                                factory.getKeyManagers(), "JVM client");
                        throw new AssertionError("Wrong pin accepted");
                    } catch (SSLHandshakeException expected) { System.out.println("PASS wrong certificate rejected"); }
                } else {
                    String name = session.connect(peer, factory.getKeyManagers(), "JVM client");
                    check(name.equals("Qt interop host") && session.supportsFiles());
                    check(session.supportsRemote());
                    Remote allowed = grants.poll(5, TimeUnit.SECONDS);
                    check(allowed != null && allowed.actions.equals(Set.of("move", "left")));
                    try {
                        session.action(allowed, "shutdown", 0, 0, "");
                        throw new AssertionError("Unauthorized action accepted");
                    } catch (IOException expected) { }
                    session.action(allowed, "move", -11, 9, "");
                    Remote revoked = grants.poll(5, TimeUnit.SECONDS);
                    check(revoked != null && revoked.actions.isEmpty());
                    session.action(allowed, "left", 0, 0, "");
                    System.out.println("PASS remote negotiation, denied action, bounded motion and revocation");
                    RemoteFiles files = new RemoteFiles(session);
                    RemoteFiles.Page first = files.list("", "", false);
                    check(first.canRead && first.canWrite && first.canStream);
                    String root = first.root;
                    byte[] original = new byte[7 * Wire.BLOCK + 91];
                    new Random(7).nextBytes(original);
                    String path = "Mélodie.mp4";
                    RemoteFiles.Progress progress = (done, size) -> check(done <= size);
                    String hash = files.transfer(root, path, original.length, new ByteArrayInputStream(original), null, progress);
                    check(hash.equals(Session.hex(MessageDigest.getInstance("SHA-256").digest(original))));
                    check(files.list(root, "", false).entries.get(0).name.equals(path));
                    ByteArrayOutputStream copy = new ByteArrayOutputStream();
                    check(hash.equals(files.transfer(root, path, original.length, null, copy, progress)));
                    check(Arrays.equals(copy.toByteArray(), original));
                    reverse.shared = true;
                    check(files.stream(root, path) == original.length);
                    for (int at : new int[]{original.length - 12, 0, 74123}) {
                        byte[] block = files.block(at);
                        check(block.length > 0 && Arrays.equals(block, Arrays.copyOfRange(original, at, at + block.length)));
                    }
                    // A Media3 loader may be interrupted while seeking or releasing a source.
                    // Drain its one reply before the next request uses the connection.
                    Thread.currentThread().interrupt();
                    try {
                        byte[] block = files.block(0);
                        check(Arrays.equals(block, Arrays.copyOf(original, block.length)));
                    } finally {
                        check(Thread.interrupted());
                    }
                    Thread.currentThread().interrupt();
                    files.cancel();
                    check(Thread.interrupted() && session.connected());
                    for (int i = 0; i < 12; ++i) {
                        check(files.stream(root, path) == original.length);
                        int at = (i * 32171) % original.length;
                        byte[] block = files.block(at);
                        check(Arrays.equals(block, Arrays.copyOfRange(original, at, at + block.length)));
                        files.cancel();
                    }
                    check(files.list(root, "", false).entries.size() == 1);
                    check(reverse.cancelled.await(8, TimeUnit.SECONDS));
                    check(session.connected());
                    System.out.println("PASS simultaneous media reads in both directions");
                    System.out.println("PASS interrupted media reads, stop and repeated seeks preserve the session");
                    try {
                        files.transfer(root, path, original.length, new ByteArrayInputStream(original), null, progress);
                        throw new AssertionError("Overwrote file");
                    } catch (Session.Rejected e) { check("EXISTS".equals(e.code)); }
                    try {
                        files.transfer(root, "cancel", original.length, new ByteArrayInputStream(original), null,
                            (done, size) -> { if (done > 0) throw new InterruptedIOException(); });
                        throw new AssertionError("Cancellation failed");
                    } catch (InterruptedIOException expected) { }
                    check(files.list(root, "", false).entries.size() == 1);
                    System.out.println("PASS Qt TLS pairing, paged list, upload/download, SHA-256, ranges, conflict and cancel");
                    session.close();
                    String port = messages.readLine();
                    check(port != null);
                    try (Session trusted = new Session(null, () -> {}, grants::add)) {
                        trusted.connect(Endpoint.trusted(peer.address.getHostAddress(), port, peer.pin),
                                factory.getKeyManagers(), "JVM client");
                        for (int i = 0; i < 3; i++) {
                            try {
                                new RemoteFiles(trusted).list("", "", false);
                                throw new AssertionError("Reconnection restored a file grant");
                            } catch (Session.Rejected e) { check("NOT_SHARED".equals(e.code)); }
                        }
                        check(trusted.supportsRemote() && grants.isEmpty());
                        System.out.println("PASS trusted reconnect, private by default on both sides");
                    }
                }
            } finally {
                session.close();
                if (!host.waitFor(5, TimeUnit.SECONDS)) host.destroyForcibly().waitFor();
            }
            check(host.exitValue() == (wrongPin ? 5 : 0));
        }
    }
}
