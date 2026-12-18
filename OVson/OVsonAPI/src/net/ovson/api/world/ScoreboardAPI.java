package net.ovson.api.world;

import java.util.List;

public final class ScoreboardAPI {
    private ScoreboardAPI() {}

    public static native String getObjectiveTitle();
    /** Sidebar lines, top to bottom; an empty list when there is no sidebar. */
    public static List<String> getLines() {
        List<String> lines = getLinesNative();
        return lines != null ? lines : java.util.Collections.<String>emptyList();
    }

    private static native List<String> getLinesNative();
}
