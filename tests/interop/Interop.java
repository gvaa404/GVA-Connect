import java.io.*;
import java.security.*;
import java.util.*;
import java.util.concurrent.TimeUnit;
import javax.net.ssl.*;
import org.gvaconnect.glp.*;
import static org.gvaconnect.glp.Wire.check;

public class Interop {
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
            Session session = new Session(null, () -> {});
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
                    RemoteFiles files = new RemoteFiles(session);
                    String root = files.list("", "", false).root;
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
                    check(files.stream(root, path) == original.length);
                    for (int at : new int[]{original.length - 12, 0, 74123}) {
                        byte[] block = files.block(at);
                        check(block.length > 0 && Arrays.equals(block, Arrays.copyOfRange(original, at, at + block.length)));
                    }
                    files.cancel();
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
                    try (Session trusted = new Session(null, () -> {})) {
                        trusted.connect(Endpoint.trusted(peer.address.getHostAddress(), port, peer.pin),
                                factory.getKeyManagers(), "JVM client");
                        for (int i = 0; i < 3; i++) {
                            try {
                                new RemoteFiles(trusted).list("", "", false);
                                throw new AssertionError("Reconnection restored a file grant");
                            } catch (Session.Rejected e) { check("NOT_SHARED".equals(e.code)); }
                        }
                        System.out.println("PASS trusted reconnect, private by default on both sides");
                    }
                }
            } finally {
                session.close();
                if (!host.waitFor(5, TimeUnit.SECONDS)) host.destroyForcibly();
                check(host.exitValue() == (wrongPin ? 5 : 0));
            }
        }
    }
}
