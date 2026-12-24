import java.util.List;

/**
 * StackWalker が、フレームを 1 回では読み切れない深さのスタックを読む場合。
 */
public class DeepStackWalk {
    static final StackWalker WALKER = StackWalker.getInstance(StackWalker.Option.RETAIN_CLASS_REFERENCE);

    static int count(int depth) {
        return depth == 0 ? WALKER.walk(frames -> (int) frames.count()) : count(depth - 1);
    }

    static List<String> middle(int depth) {
        return depth == 0
                ? WALKER.walk(frames -> frames.skip(30).limit(2).map(StackWalker.StackFrame::getMethodName).toList())
                : middle(depth - 1);
    }

    static String fail(int depth) {
        if (depth > 0)
            return fail(depth - 1);
        try {
            return WALKER.walk(frames -> {
                throw new IllegalStateException("walked " + frames.skip(40).findFirst().orElseThrow().getMethodName());
            });
        } catch (IllegalStateException e) {
            return e.getMessage();
        }
    }

    public static void main(String[] args) {
        int total = 0;
        for (int i = 0; i < 100; i++) {
            total += count(150) - count(20);
            middle(100);
            fail(100);
        }
        System.out.println(total);
        System.out.println(middle(100));
        System.out.println(fail(100));
    }
}
