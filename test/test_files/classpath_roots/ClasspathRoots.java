import java.net.URL;
import java.util.Collections;

/**
 * 空の名前でリソースを探し、クラスパスのディレクトリそのものを取り出す場合。
 */
public class ClasspathRoots {
    public static void main(String[] args) throws Exception {
        for (URL url : Collections.list(ClasspathRoots.class.getClassLoader().getResources("")))
            System.out.println(url.getProtocol() + " " + url.getPath().endsWith("/classpath_roots/"));
    }
}
