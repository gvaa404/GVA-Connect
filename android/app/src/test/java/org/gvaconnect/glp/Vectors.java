package org.gvaconnect.glp;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Iterator;
import java.util.Objects;
import org.json.JSONArray;
import org.json.JSONObject;
import static org.gvaconnect.glp.Wire.*;

public final class Vectors {
    // Android's JSONObject lacks the JVM library's similar() method.
    private static void compareJson(Object actual, Object expected) throws IOException {
        if (expected instanceof JSONObject) {
            check(actual instanceof JSONObject);
            JSONObject left = (JSONObject)actual;
            JSONObject right = (JSONObject)expected;
            check(left.length() == right.length());
            for (Iterator<String> keys = right.keys(); keys.hasNext();) {
                String name = keys.next();
                check(left.has(name));
                compareJson(left.opt(name), right.opt(name));
            }
        } else if (expected instanceof JSONArray) {
            check(actual instanceof JSONArray);
            JSONArray left = (JSONArray)actual;
            JSONArray right = (JSONArray)expected;
            check(left.length() == right.length());
            for (int i = 0; i < right.length(); i++) compareJson(left.opt(i), right.opt(i));
        } else check(Objects.equals(actual, expected));
    }

    private static byte[] decode(String hex) {
        byte[] bytes = new byte[hex.length()/2];
        for (int i = 0; i < bytes.length; i++)
            bytes[i] = (byte)Integer.parseInt(hex.substring(i*2, i*2+2), 16);
        return bytes;
    }

    public static void verify() throws Exception {
        for (String group : new String[]{"control", "files"}) {
            try (InputStream input = Vectors.class.getResourceAsStream("/" + group + ".json")) {
                JSONArray examples = new JSONArray(new String(input.readAllBytes(), StandardCharsets.UTF_8));
                check(examples.length() >= 6);
                for (int i = 0; i < examples.length(); i++) {
                    JSONObject test = examples.getJSONObject(i);
                    boolean valid = test.has("type") || test.has("decoded");
                    byte[] bytes = decode(test.getString("wire"));
                    Packet packet;
                    try {
                        packet = read(new DataInputStream(new ByteArrayInputStream(bytes)));
                    } catch (IOException e) {
                        if (valid) throw e;
                        continue;
                    }
                    check(valid);
                    JSONObject expected = test.has("decoded") ? test.getJSONObject("decoded") : test;
                    check(packet.type.equals(text(expected,"type")) && packet.id.equals(text(expected,"request_id")));
                    if (test.has("type")) {
                        check(number(packet.body, "offset") == number(test, "offset"));
                        check(Session.hex(packet.data).equals(test.getString("data_hex")));
                        ByteArrayOutputStream out = new ByteArrayOutputStream();
                        write(new DataOutputStream(out), packet);
                        check(Arrays.equals(bytes, out.toByteArray()));
                    } else compareJson(packet.body, expected.getJSONObject("payload"));
                }
            }
        }
        for (String invalid : new String[]{"../escape", "folder/.hidden", "link\\file", "//", "a//b", "/abs", "a\nb"}) {
            try { path(invalid, false); throw new AssertionError("Invalid path accepted"); }
            catch (IOException expected) { }
        }
        path("Music/Mélodie.mp3", false);
    }
}
