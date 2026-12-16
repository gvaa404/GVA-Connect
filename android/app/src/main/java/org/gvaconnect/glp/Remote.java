package org.gvaconnect.glp;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Collections;
import java.util.LinkedHashSet;
import java.util.Set;
import org.json.JSONArray;
import org.json.JSONObject;
import static org.gvaconnect.glp.Wire.*;

/** No grant survives a connection or an update to the owner's selection. */
public final class Remote {
    public static final Remote NONE = new Remote("", Collections.emptySet());
    public final String id;
    public final Set<String> actions;

    private Remote(String grant, Set<String> actions) {
        this.id = grant;
        this.actions = Collections.unmodifiableSet(actions);
    }

    static Remote parse(Packet packet, long sequence) throws IOException {
        check(packet.type.equals("REMOTE_STATE") && packet.id.equals("g" + sequence)
                && packet.body.length() == 1);
        JSONArray items = packet.body.optJSONArray("actions");
        check(items != null && items.length() <= 32);
        Set<String> names = new LinkedHashSet<>();
        for (int i = 0; i < items.length(); i++) {
            Object value = items.opt(i);
            check(value instanceof String && ((String)value).matches("[a-z_]{1,24}") && names.add((String)value));
        }
        return new Remote(packet.id, names);
    }

    JSONObject payload(String op, int x, int y, String value) throws IOException {
        check(!id.isEmpty() && (actions.contains(op) || (op.equals("stop") && !actions.isEmpty())));
        if (op.equals("move")) {
            check(x >= -512 && x <= 512 && y >= -512 && y <= 512);
            return json("grant", id, "op", op, "x", x, "y", y);
        }
        if (op.equals("text")) {
            check(validText(value));
            return json("grant", id, "op", op, "text", value);
        }
        return json("grant", id, "op", op);
    }

    public static boolean validText(String value) {
        return !value.isEmpty() && value.getBytes(StandardCharsets.UTF_8).length <= 256
                && !value.matches("(?s).*[\\p{C}\\p{Zl}\\p{Zp}].*");
    }
}
