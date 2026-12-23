import java.io.InputStream;
import java.util.function.Supplier;

/**
 * メソッドの参照の解決が自作のローダーの loadClass を呼び、その途中の GC で呼び出しの対象が動く場合。
 */
public class GcWhileResolving {
    static Object kept;

    public static class Target {
        private final String value = "target";

        public String name() {
            return value;
        }
    }

    public interface Named {
        String label();
    }

    public static class Labeled implements Named {
        private final String value = "labeled";

        public String label() {
            return value;
        }
    }

    // 前に捨てるオブジェクトを置いてから作るので、GC で必ず動く
    static void leaveGarbage() {
        for (int i = 0; i < 256; i++)
            kept = new byte[4096];
        kept = null;
    }

    public static Target target() {
        leaveGarbage();
        return new Target();
    }

    public static Named named() {
        leaveGarbage();
        return new Labeled();
    }

    // 戻り値の型は呼ぶだけでは読まれないので、Target と Named は次の呼び出しの解決で初めて読まれる
    public static class VirtualCaller implements Supplier<String> {
        public String get() {
            return target().name();
        }
    }

    public static class InterfaceCaller implements Supplier<String> {
        public String get() {
            return named().label();
        }
    }

    static class Loader extends ClassLoader {
        Loader() {
            super(GcWhileResolving.class.getClassLoader());
        }

        @Override
        public Class<?> loadClass(String name) throws ClassNotFoundException {
            if (name.endsWith("Caller")) {
                try (InputStream in = getParent().getResourceAsStream(name + ".class")) {
                    byte[] bytes = in.readAllBytes();
                    return defineClass(name, bytes, 0, bytes.length);
                } catch (java.io.IOException e) {
                    throw new ClassNotFoundException(name, e);
                }
            }
            if (name.endsWith("$Target") || name.endsWith("$Named")) {
                System.gc();
                // 対象が元あった場所まで、別のオブジェクトの中身で埋める
                byte[][] filler = new byte[2048][];
                for (int i = 0; i < filler.length; i++)
                    filler[i] = new byte[4096];
                kept = filler;
            }
            return super.loadClass(name);
        }
    }

    public static void main(String[] args) throws Exception {
        for (String caller : new String[] {"VirtualCaller", "InterfaceCaller"}) {
            Class<?> loaded = new Loader().loadClass("GcWhileResolving$" + caller);
            System.out.println(((Supplier<?>) loaded.getDeclaredConstructor().newInstance()).get());
        }
    }
}
