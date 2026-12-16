package org.gvaconnect.glp;

import org.junit.Test;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.EOFException;
import java.io.IOException;
import java.util.Arrays;

import static org.junit.Assert.*;

public class WireTest {
    @Test public void controlsRequireCurrentGrantAndBoundedInput() throws Exception {
        var actions = new org.json.JSONArray().put("move").put("text");
        var state = new Wire.Packet("REMOTE_STATE", "g1", Wire.json("actions", actions), null);
        Remote grant = Remote.parse(state, 1);
        assertEquals("g1", grant.payload("move", -512, 0, "").getString("grant"));
        assertThrows(IOException.class, () -> Remote.parse(state, 2));
        assertThrows(IOException.class, () -> Remote.NONE.payload("move", 1, 1, ""));
        assertThrows(IOException.class, () -> grant.payload("shutdown", 0, 0, ""));
        assertThrows(IOException.class, () -> grant.payload("move", 513, 0, ""));
        assertThrows(IOException.class, () -> grant.payload("text", 0, 0, "a\nb"));
        assertFalse(Remote.validText("é".repeat(129)));
        assertTrue(Remote.validText("Hello 世界"));
        actions.put("move");
        assertThrows(IOException.class, () -> Remote.parse(state, 1));
    }

    @Test public void crossPlatformVectors() throws Exception {
        Vectors.verify();
    }

    @Test public void listingOnlyOffersGrantedActions() throws Exception {
        String root = Session.randomId();
        var fields = Wire.json("root", root, "more", false, "entries", new org.json.JSONArray());
        var legacy = new RemoteFiles.Page("", "", fields);
        assertTrue(legacy.canRead && legacy.canStream && legacy.canWrite);
        var access = Wire.json("read", true, "stream", false, "write", false, "delete", false);
        fields.put("access", access);
        var readOnly = new RemoteFiles.Page("", "", fields);
        assertTrue(readOnly.canRead);
        assertFalse(readOnly.canWrite || readOnly.canStream);
        access.put("read", false).put("stream", true);
        assertFalse(new RemoteFiles.Page("", "", fields).canStream);
        access.put("stream", "true");
        assertThrows(IOException.class, () -> new RemoteFiles.Page("", "", fields));
    }

    @Test public void rejectMalformedInvitationsBeforeConnecting() throws Exception {
        String pin = Session.randomId();
        String token = Session.randomId();
        String valid = "GLP1|127.0.0.1|45820|" + pin + "|" + token;
        Endpoint target = Endpoint.pair(valid);
        assertTrue(target.address.isLoopbackAddress());
        assertEquals(45820, target.port);
        assertEquals(pin, target.pin);
        for (String value : new String[]{
                valid.replace("GLP1", "GLP2"), valid.replace("127.0.0.1", "localhost"),
                valid.replace("127.0.0.1", "127.0.0.01"), valid.replace("|45820|", "|80|"),
                valid.replace("|45820|", "|65536|"), valid.replace(pin, "invalid"),
                valid.substring(0, valid.length() - 1), valid + "|extra"
        }) assertThrows(IOException.class, () -> Endpoint.pair(value));
    }

    @Test public void truncatedBlocksNeverDeliverPartialData() throws Exception {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        byte[] content = new byte[Wire.BLOCK];
        Arrays.fill(content, (byte) 0x80);
        Wire.write(new DataOutputStream(bytes),
                new Wire.Packet("FILE_BLOCK", "f2", Wire.json("offset", "5368709120"), content));
        byte[] frame = bytes.toByteArray();
        for (int length : new int[]{0, 3, 4, 5, 12, 20, 21, frame.length - 1}) {
            DataInputStream input = new DataInputStream(new ByteArrayInputStream(frame, 0, length));
            assertThrows(EOFException.class, () -> Wire.read(input));
        }
        Wire.Packet packet = Wire.read(new DataInputStream(new ByteArrayInputStream(frame)));
        assertArrayEquals(content, packet.data);
        assertEquals(5368709120L, Wire.number(packet.body, "offset"));
    }

    @Test public void rejectNonCanonicalOrOverflowingOffsets() {
        for (String offset : new String[]{"", "00", "-1", "+1", "1.0", " 1", "9223372036854775808"}) {
            assertThrows(IOException.class, () -> Wire.number(Wire.json("offset", offset), "offset"));
        }
    }
}
