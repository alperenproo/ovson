package net.ovson.api.command;

/** Runs when the player types a command registered with {@link CommandAPI}. */
public interface CommandHandler {
    void onCommand(CommandContext ctx);
}
