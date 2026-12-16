package org.gvaconnect.glp;

import java.io.IOException;
import java.net.*;
import java.util.Enumeration;

import static org.gvaconnect.glp.Wire.*;

/** Only numeric, on-link endpoints. Discovery never supplies an identity. */
public final class Endpoint {
    public final InetAddress address;
    public final int port;
    public final String pin;
    final String token;

    private Endpoint(String address, String port, String pin, String token) throws IOException {
        check(address.length() <= 39 && address.matches("[0-9a-fA-F:.]+"));
        if (address.contains(":")) {
            this.address = InetAddress.getByName(address);
            check(this.address instanceof Inet6Address);
        } else {
            check(address.matches("[0-9]{1,3}(\\.[0-9]{1,3}){3}"));
            this.address = InetAddress.getByName(address);
            check(address.equals(this.address.getHostAddress()));
        }
        check(port.matches("[1-9][0-9]{3,4}"));
        this.port = Integer.parseInt(port);
        check(this.port >= 1024 && this.port <= 65535 && PIN.matcher(pin).matches());
        this.pin = pin;
        this.token = token;
    }

    public static Endpoint pair(String invitation) throws IOException {
        check(invitation.length() <= 240);
        String[] parts = invitation.split("\\|", -1);
        check(parts.length == 5 && parts[0].equals("GLP1") && PIN.matcher(parts[4]).matches());
        return new Endpoint(parts[1], parts[2], parts[3], parts[4]);
    }

    public static Endpoint trusted(String address, String port, String pin) throws IOException {
        return new Endpoint(address, port, pin, "");
    }

    public static boolean onLink(InetAddress addr) throws SocketException {
        if (addr.isLoopbackAddress()) return true;
        byte[] ip = addr.getAddress();
        if (ip.length == 4 ? !addr.isSiteLocalAddress() && !addr.isLinkLocalAddress()
                           : (ip[0] & 0xfe) != 0xfc) return false;
        Enumeration<NetworkInterface> all = NetworkInterface.getNetworkInterfaces();
        while (all != null && all.hasMoreElements()) {
            NetworkInterface network = all.nextElement();
            if (!network.isUp() || network.isLoopback()) continue;
            for (InterfaceAddress entry : network.getInterfaceAddresses()) {
                byte[] local = entry.getAddress().getAddress();
                int bits = entry.getNetworkPrefixLength();
                if (local.length != ip.length || bits <= 0 || bits > ip.length * 8) continue;
                int i = 0;
                while (i < bits && ((local[i/8] ^ ip[i/8]) & (128 >> (i%8))) == 0) i++;
                if (i == bits) return true;
            }
        }
        return false;
    }
}
