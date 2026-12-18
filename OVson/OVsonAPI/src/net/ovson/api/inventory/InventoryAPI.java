package net.ovson.api.inventory;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;
import net.ovson.api.model.ItemStack;

/**
 * Your inventory and the open container.
 *
 * Slot numbers in this class are <b>player inventory indexes</b>:
 * 0-8 hotbar, 9-35 main inventory, 36-39 armor (36 boots ... 39 helmet).
 * {@link #click} is the exception: it takes raw window slot numbers.
 */
public final class InventoryAPI {
    private InventoryAPI() {}

    private static Object inv() { return Mc.get(Game.player(), Game.PLAYER, "inventory"); }

    private static Object stackAt(int slot) {
        Object inv = inv();
        if (inv == null) return null;
        if (slot >= 36 && slot < 40) {
            Object armor = Mc.get(inv, Game.INV_PLAYER, "armorInventory");
            return armor instanceof Object[] ? ((Object[]) armor)[slot - 36] : null;
        }
        if (slot < 0 || slot >= 36) return null;
        Object main = Mc.get(inv, Game.INV_PLAYER, "mainInventory");
        return main instanceof Object[] ? ((Object[]) main)[slot] : null;
    }

    /** Player inventory index -> slot number of the inventory window. */
    private static int toWindowSlot(int slot) {
        if (slot >= 0 && slot < 9) return 36 + slot;
        if (slot < 36) return slot;
        if (slot < 40) return 8 - (slot - 36);  // 36 boots->8 ... 39 helmet->5
        return slot;
    }

    private static int inventoryWindowId() {
        Object c = Mc.get(Game.player(), Game.PLAYER, "inventoryContainer");
        return Mc.getInt(c, Game.CONTAINER, "windowId");
    }

    private static void windowClick(int windowId, int slot, int button, int mode) {
        Game.runOnMain(() -> Mc.call(Game.controller(), Game.CONTROLLER, "windowClick",
                "(IIIILnet/minecraft/entity/player/EntityPlayer;)Lnet/minecraft/item/ItemStack;",
                windowId, slot, button, mode, Game.player()));
    }

    // ---------------------------------------------------------------- hotbar

    public static int getCurrentSlot() { return Mc.getInt(inv(), Game.INV_PLAYER, "currentItem"); }

    /** Selects a hotbar slot (0-8). */
    public static void setCurrentSlot(int slot) {
        if (slot < 0 || slot > 8) return;
        Mc.set(inv(), Game.INV_PLAYER, "currentItem", slot);
    }

    /**
     * Raw window click: windowId (0 = your inventory), window slot number,
     * mouse button (0 left, 1 right). Uses click mode 0 (normal pickup).
     */
    public static void click(int windowId, int slot, int button) {
        windowClick(windowId, slot, button, 0);
    }

    public static ItemStack getStackInSlot(int slot) { return Game.toApiStack(stackAt(slot)); }

    /** Number of player inventory slots without armor (36). */
    public static int getSize() { return 36; }

    public static ItemStack getHotbarItem(int slot) {
        return slot < 0 || slot > 8 ? null : Game.toApiStack(stackAt(slot));
    }

    /** First hotbar slot holding the item id, or -1. */
    public static int findItemInHotbar(String id) {
        String want = Game.stripNamespace(id);
        for (int i = 0; i < 9; i++) {
            ItemStack s = getStackInSlot(i);
            if (s != null && want.equals(s.type)) return i;
        }
        return -1;
    }

    // ----------------------------------------------------------------- armor

    public static ItemStack getHelmet() { return getStackInSlot(39); }
    public static ItemStack getChestplate() { return getStackInSlot(38); }
    public static ItemStack getLeggings() { return getStackInSlot(37); }
    public static ItemStack getBoots() { return getStackInSlot(36); }

    // ------------------------------------------------------------- container

    private static Object openContainer() { return Mc.get(Game.player(), Game.PLAYER, "openContainer"); }

    private static Object chestInventory() {
        Object c = openContainer();
        if (!Mc.isInstance("net.minecraft.inventory.ContainerChest", c)) return null;
        return Mc.call(c, "net.minecraft.inventory.ContainerChest", "getLowerChestInventory",
                "()Lnet/minecraft/inventory/IInventory;");
    }

    /** Slots of the open chest (27 / 54), 0 when no chest is open. */
    public static int getChestSize() {
        return Mc.getInt0(Mc.call(chestInventory(), Game.IINVENTORY, "getSizeInventory", "()I"));
    }

    public static ItemStack getStackInChestSlot(int slot) {
        Object chest = chestInventory();
        if (chest == null) return null;
        return Game.toApiStack(Mc.call(chest, Game.IINVENTORY, "getStackInSlot",
                "(I)Lnet/minecraft/item/ItemStack;", slot));
    }

    /** Title of the open chest/container ("" when none). */
    public static String getContainerTitle() {
        Object chest = chestInventory();
        if (chest == null) return "";
        Object name = Mc.call(chest, "net.minecraft.world.IWorldNameable", "getDisplayName",
                "()Lnet/minecraft/util/IChatComponent;");
        return Game.chatText(name, false);
    }

    /** True while any container other than your own inventory is open. */
    public static boolean isContainerOpen() {
        Object open = openContainer();
        Object own = Mc.get(Game.player(), Game.PLAYER, "inventoryContainer");
        return open != null && open != own;
    }

    // -------------------------------------------------------------- crafting

    /** Output of your 2x2 crafting grid. */
    public static ItemStack getCraftResult() { return craftSlot(0); }

    /** Your 2x2 crafting grid, slots 0-3. */
    public static ItemStack getStackInCraftingSlot(int slot) {
        return slot < 0 || slot > 3 ? null : craftSlot(slot + 1);
    }

    private static ItemStack craftSlot(int windowSlot) {
        Object c = Mc.get(Game.player(), Game.PLAYER, "inventoryContainer");
        Object s = Mc.call(c, Game.CONTAINER, "getSlot", "(I)Lnet/minecraft/inventory/Slot;", windowSlot);
        return Game.toApiStack(Mc.call(s, Game.SLOT, "getStack", "()Lnet/minecraft/item/ItemStack;"));
    }

    // ----------------------------------------------------------------- items

    /** Total count of the item id across inventory + hotbar. */
    public static int countItem(String id) {
        String want = Game.stripNamespace(id);
        int total = 0;
        for (int i = 0; i < 36; i++) {
            ItemStack s = getStackInSlot(i);
            if (s != null && want.equals(s.type)) total += s.stackSize;
        }
        return total;
    }

    /** First inventory index holding the item id, or -1. */
    public static int findItem(String id) {
        String want = Game.stripNamespace(id);
        for (int i = 0; i < 36; i++) {
            ItemStack s = getStackInSlot(i);
            if (s != null && want.equals(s.type)) return i;
        }
        return -1;
    }

    /** Drops the whole stack in the inventory slot. */
    public static void dropItem(int slot) {
        windowClick(inventoryWindowId(), toWindowSlot(slot), 1, 4);
    }

    /** Drops every stack of the item id. */
    public static void dropAllItems(String id) {
        String want = Game.stripNamespace(id);
        for (int i = 0; i < 36; i++) {
            ItemStack s = getStackInSlot(i);
            if (s != null && want.equals(s.type)) dropItem(i);
        }
    }

    /** Swaps two inventory slots (works with your inventory closed). */
    public static void swapSlots(int fromSlot, int toSlot) {
        int wid = inventoryWindowId();
        if (toSlot >= 0 && toSlot < 9) {
            windowClick(wid, toWindowSlot(fromSlot), toSlot, 2);  // hotbar swap
        } else if (fromSlot >= 0 && fromSlot < 9) {
            windowClick(wid, toWindowSlot(toSlot), fromSlot, 2);
        } else {
            int a = toWindowSlot(fromSlot), b = toWindowSlot(toSlot);
            windowClick(wid, a, 0, 0);
            windowClick(wid, b, 0, 0);
            windowClick(wid, a, 0, 0);
        }
    }

    public static void openInventory() {
        Game.runOnMain(() -> {
            Object gui = Mc.construct("net.minecraft.client.gui.inventory.GuiInventory",
                    "(Lnet/minecraft/entity/player/EntityPlayer;)V", Game.player());
            Mc.call(Game.mc(), Game.MINECRAFT, "displayGuiScreen", "(Lnet/minecraft/client/gui/GuiScreen;)V", gui);
        });
    }

    /** Closes the open screen/container (tells the server too). */
    public static void closeScreen() {
        Game.runOnMain(() -> Mc.call(Game.player(), Game.PLAYER_SP, "closeScreen", "()V"));
    }
}
