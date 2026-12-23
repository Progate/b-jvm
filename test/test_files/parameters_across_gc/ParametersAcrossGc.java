import java.io.IOException;
import java.io.InputStream;
import java.lang.reflect.Method;
import java.lang.reflect.Parameter;

/**
 * VM が覚えている Method のオブジェクトが GC で動いたあとに、引数の情報を読む場合。
 *
 * クラスに引数の名前が要るので、javac に -parameters を付けてコンパイルする
 */
public class ParametersAcrossGc {
    // どのメソッドも同じ形にして、Method のオブジェクトを等間隔に並べる
    public static class Sample {
        void a(String first, int second) {}
        void b(String first, int second) {}
        void c(String first, int second) {}
        void d(String first, int second) {}
        void e(String first, int second) {}
        void f(String first, int second) {}
        void g(String first, int second) {}
        void h(String first, int second) {}
    }

    static class Loader extends ClassLoader {
        Class<?> define(byte[] bytes) {
            return defineClass("ParametersAcrossGc$Sample", bytes, 0, bytes.length);
        }
    }

    static Object garbage;

    static byte[] sampleBytes() throws IOException {
        try (InputStream in = ParametersAcrossGc.class.getResourceAsStream("ParametersAcrossGc$Sample.class")) {
            return in.readAllBytes();
        }
    }

    public static void main(String[] args) throws IOException {
        byte[] bytes = sampleBytes();
        for (int i = 0; i < 64; i++) {
            Class<?> sample = new Loader().define(bytes);
            System.gc();
            // 前に捨てるオブジェクトを置いて GC で動かす。動く距離を 8 バイトずつ変え、隣の Method の元の場所に重なる回を作る
            garbage = new byte[8 * i];
            Method[] methods = sample.getDeclaredMethods();
            garbage = null;
            System.gc();
            for (Method method : methods) {
                for (Parameter parameter : method.getParameters()) {
                    if (!parameter.isNamePresent() || !parameter.getDeclaringExecutable().equals(method)) {
                        System.out.println("wrong executable: " + method);
                        return;
                    }
                }
            }
        }
        System.out.println("ok");
    }
}
