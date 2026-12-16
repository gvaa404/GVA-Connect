package org.gvaconnect.glp;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.regex.Pattern;

/** GLP 1 framing. All byte counts are checked before allocating payloads. */
public final class Wire {
    private Wire() {}
    public static final int BLOCK = 60 * 1024;
    static final Pattern PIN = Pattern.compile("[a-f0-9]{64}");
    private static final Pattern TYPE = Pattern.compile("[A-Z][A-Z_]{0,31}");
    private static final Pattern ID = Pattern.compile("[A-Za-z0-9_-]{1,64}");
    private static final Pattern PART = Pattern.compile("[^/\\\\\\p{C}]+");

    public static class Packet {
        public final String type, id;
        public final JSONObject body;
        public final byte[] data;

        public Packet(String type, String id, JSONObject body, byte[] data) {
            this.type = type;
            this.id = id;
            this.body = body;
            this.data = data;
        }
    }

    public static void check(boolean valid) throws IOException {
        if (!valid) throw new IOException("Invalid GLP message");
    }

    public static JSONObject json(Object... pairs) throws IOException {
        try {
            JSONObject obj = new JSONObject();
            for (int i = 0; i < pairs.length; i += 2) obj.put((String)pairs[i], pairs[i + 1]);
            return obj;
        } catch (JSONException e) {
            throw new IOException("Invalid JSON fields");
        }
    }

    public static String text(JSONObject body, String key) throws IOException {
        Object value = body.opt(key);
        check(value instanceof String);
        return (String)value;
    }

    public static long number(JSONObject body, String key) throws IOException {
        String field = text(body, key);
        try {
            long n = Long.parseLong(field);
            check(n >= 0 && Long.toString(n).equals(field));
            return n;
        } catch (NumberFormatException e) {
            throw new IOException("Invalid GLP number");
        }
    }

    public static boolean validPart(String part) {
        return !part.startsWith(".") && PART.matcher(part).matches()
                && part.getBytes(StandardCharsets.UTF_8).length <= 255;
    }

    public static void path(String value, boolean root) throws IOException {
        if (value.isEmpty() && root) return;
        check(value.getBytes(StandardCharsets.UTF_8).length <= 2048);
        for (String part : value.split("/", -1)) check(validPart(part));
    }

    public static Packet read(DataInputStream in) throws IOException {
        int prefix = in.readInt();
        if (prefix < 0) {
            int size = prefix & Integer.MAX_VALUE;
            check(size > 17 && size <= BLOCK + 17);
            int tag = in.readUnsignedByte();
            long id = in.readLong(), offset = in.readLong();
            check((tag == 'D' || tag == 'U') && id != 0 && offset >= 0);
            byte[] data = new byte[size - 17];
            in.readFully(data);
            return new Packet(tag == 'D' ? "FILE_BLOCK" : "FILE_PUT", "f" + Long.toUnsignedString(id),
                    json("offset", Long.toString(offset)), data);
        }
        check(prefix > 0 && prefix <= 65536);
        byte[] bytes = new byte[prefix];
        in.readFully(bytes);
        try {
            String value = StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes)).toString().trim();
            // Bound nesting before invoking the Android JSON parser.
            int depth = 0;
            boolean quoted = false;
            for (int i = 0; i < value.length(); i++) {
                char c = value.charAt(i);
                if (quoted && c == '\\') { i++; continue; }
                if (c == '"') quoted = !quoted;
                if (quoted) continue;
                if (c == '{' || c == '[') check(++depth <= 12);
                if (c == '}' || c == ']') check(--depth > 0 || (depth == 0 && i == value.length() - 1));
            }
            check(depth == 0 && !quoted);
            JSONObject obj = new JSONObject(value);
            String type = text(obj, "type"), id = text(obj, "request_id");
            check(obj.length() == 4 && Integer.valueOf(1).equals(obj.opt("version"))
                    && TYPE.matcher(type).matches() && ID.matcher(id).matches()
                    && !type.equals("FILE_BLOCK") && !type.equals("FILE_PUT"));
            return new Packet(type, id, obj.getJSONObject("payload"), null);
        } catch (JSONException e) {
            throw new IOException("Invalid GLP control record");
        }
    }

    public static void write(DataOutputStream out, Packet packet) throws IOException {
        if (packet.data != null) {
            check(packet.data.length > 0 && packet.data.length <= BLOCK
                    && ("FILE_PUT".equals(packet.type) || "FILE_BLOCK".equals(packet.type)));
            long offset = number(packet.body, "offset");
            long id = Long.parseUnsignedLong(packet.id.substring(1));
            check(id != 0 && packet.id.equals("f" + Long.toUnsignedString(id)));
            out.writeInt(0x80000000 | (17 + packet.data.length));
            out.writeByte("FILE_PUT".equals(packet.type) ? 'U' : 'D');
            out.writeLong(id);
            out.writeLong(offset);
            out.write(packet.data);
        } else {
            byte[] bytes = json("version", 1, "type", packet.type, "request_id", packet.id,
                    "payload", packet.body).toString().getBytes(StandardCharsets.UTF_8);
            check(bytes.length <= 65536);
            out.writeInt(bytes.length);
            out.write(bytes);
        }
        out.flush();
    }
}
