package org.gvaconnect.glp;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.*;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.ArrayList;
import java.util.List;
import static org.gvaconnect.glp.Wire.*;

/** Synchronous API for an I/O worker. Only one outbound file per session. */
public final class RemoteFiles {
    public interface Progress { void update(long done, long size) throws IOException; }
    public static final class Entry {
        public final String name;
        public final long size, modified;
        public final boolean directory;
        Entry(JSONObject item) throws IOException {
            name = text(item, "name");
            check(validPart(name) && item.opt("directory") instanceof Boolean);
            directory = item.optBoolean("directory");
            size = number(item, "size");
            try { modified = Long.parseLong(text(item, "modified")); }
            catch (NumberFormatException e) { throw new IOException("Invalid modification date"); }
        }
    }
    public static final class Page {
        public final List<Entry> entries = new ArrayList<>();
        public final String root, path;
        public final boolean more;
        public final boolean canRead, canWrite, canStream;
        Page(String path, String previous, JSONObject fields) throws IOException {
            this.path = path;
            root = text(fields, "root");
            check(PIN.matcher(root).matches() && (previous.isEmpty() || previous.equals(root)));
            check(fields.opt("more") instanceof Boolean);
            more = fields.optBoolean("more");
            // Old peers omit the hint. The file owner always checks the actual request.
            JSONObject access = fields.optJSONObject("access");
            if (fields.has("access")) {
                check(access != null);
                for (String key : new String[]{"read", "write", "stream", "delete"})
                    check(access.opt(key) instanceof Boolean);
            }
            canRead = access == null || access.optBoolean("read");
            canWrite = access == null || access.optBoolean("write");
            canStream = canRead && (access == null || access.optBoolean("stream"));
            JSONArray list = fields.optJSONArray("entries");
            check(list != null && list.length() <= 64);
            for (int i = 0; i < list.length(); i++) {
                JSONObject item = list.optJSONObject(i);
                check(item != null);
                entries.add(new Entry(item));
            }
        }
    }

    private final Session link;
    public RemoteFiles(Session link) { this.link = link; }

    public Page list(String root, String folder, boolean next) throws IOException {
        path(folder, true);
        return new Page(folder, root, link.request("FILE_LIST",
                json("root", root, "path", folder, "next", next), null).body);
    }

    private long open(String root, String name, String mode, long size) throws IOException {
        path(name, false);
        check(PIN.matcher(root).matches() && size >= 0);
        Packet reply = link.request("FILE_OPEN", json("root", root, "path", name,
                "mode", mode, "size", Long.toString(size)), null);
        try { return number(reply.body, "size"); }
        catch (IOException e) { cancel(); throw e; }
    }

    public long stream(String root, String name) throws IOException {
        return open(root, name, "stream", 0);
    }

    public byte[] block(long offset) throws IOException {
        Packet response = link.request("FILE_GET", json("offset", Long.toString(offset)), null);
        check(number(response.body, "offset") == offset);
        return response.data;
    }

    public void cancel() {
        try { link.request("FILE_CANCEL", json(), null); }
        catch (IOException ignored) { }
    }

    public String transfer(String root, String name, long length, InputStream source,
                           OutputStream target, Progress progress) throws Exception {
        boolean upload = source != null;
        check(upload != (target != null));
        MessageDigest hash = MessageDigest.getInstance("SHA-256");
        long size = open(root, name, upload ? "write" : "read", upload ? length : 0);
        boolean finished = false;
        try {
            if (size != length) throw new IOException("Source size changed");
            long offset = 0;
            progress.update(offset, size);
            byte[] buffer = new byte[BLOCK];
            while (offset < size) {
                if (upload) {
                    int count = source.read(buffer, 0, (int)Math.min(size - offset, BLOCK));
                    if (count <= 0) throw new EOFException();
                    byte[] bytes = count == BLOCK ? buffer : Arrays.copyOf(buffer, count);
                    Packet ack = link.request("FILE_PUT", json("offset", Long.toString(offset)), bytes);
                    check(number(ack.body, "offset") == offset + count);
                    hash.update(bytes);
                    offset += count;
                } else {
                    byte[] bytes = block(offset);
                    check(bytes.length <= size - offset);
                    target.write(bytes);
                    hash.update(bytes);
                    offset += bytes.length;
                }
                progress.update(offset, size);
            }
            if (upload) check(source.read() == -1);
            else target.flush();
            String digest = Session.hex(hash.digest());
            JSONObject answer = link.request("FILE_FINISH", upload ? json("sha256", digest) : json(), null).body;
            finished = true;
            if (!digest.equals(text(answer, "sha256"))) throw new IOException("Transfer verification failed");
            return digest;
        } finally {
            if (!finished) cancel();
        }
    }
}
