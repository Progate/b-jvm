import java.io.IOException;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;

/**
 * 相手が閉じたソケットに書き続ける場合。
 */
public class BrokenPipe {
    public static void main(String[] args) throws Exception {
        try (ServerSocket server = new ServerSocket(0, 1, InetAddress.getLoopbackAddress());
             Socket client = new Socket(server.getInetAddress(), server.getLocalPort());
             Socket accepted = server.accept()) {
            client.close();
            try {
                for (int i = 0; i < 50; i++) {
                    accepted.getOutputStream().write(new byte[4096]);
                    Thread.sleep(10);
                }
                System.out.println("no exception");
            } catch (IOException e) {
                System.out.println(e.getClass().getName());
            }
        }
        System.out.println("still running");
    }
}
