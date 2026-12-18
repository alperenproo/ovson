package net.ovson.api.world;

import net.ovson.api.bridge.Bridge;

import java.util.Locale;
import java.util.Map;

/**
 * The beds of the game and what defends them. The data comes from the
 * BedPlates plugin: without it (or with its module off) both methods return "".
 */
public class BedDefenseAPI {
    /** "x,y,z" of the team's bed ("Red", "Blue", ...; case does not matter), "" when unknown. */
    public static String getBedLocation(String teamColor) {
        return get(teamColor, 0);
    }

    /** Block names of the bed's defense, comma-separated, "" when unknown. */
    public static String getBedLayers(String teamColor) {
        return get(teamColor, 1);
    }

    private static String get(String teamColor, int i) {
        Object beds = Bridge.get("BedPlates.beds");
        if (teamColor == null || !(beds instanceof Map)) return "";
        Object bed = ((Map<?, ?>) beds).get(teamColor.toLowerCase(Locale.ROOT));
        return bed instanceof String[] ? ((String[]) bed)[i] : "";
    }
}
