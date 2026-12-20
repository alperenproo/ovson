package net.ovson.api.ui;

import net.ovson.api.render.RenderAPI;

import java.util.ArrayList;
import java.util.List;
import java.util.function.Consumer;

/** A list to scroll through and choose from. Since API 1.4. */
public class ListView extends Widget {
    private static final float ROW = 14;

    private List<String> items = new ArrayList<>();
    private final Consumer<Integer> onSelect;
    private int selected = -1;
    private float scroll, grabbed = -1;

    /** @param onSelect gets the index of the row the player clicked; may be null */
    public ListView(float x, float y, float width, float height, List<String> items, Consumer<Integer> onSelect) {
        super(x, y, width, height);
        this.onSelect = onSelect;
        setItems(items);
    }

    public final void setItems(List<String> items) {
        this.items = items == null ? new ArrayList<>() : new ArrayList<>(items);
        if (selected >= this.items.size()) selected = -1;
        scrollTo(scroll);
    }

    public final List<String> getItems() {
        return new ArrayList<>(items);
    }

    /** Index of the chosen row, -1 for none. */
    public final int getSelected() {
        return selected;
    }

    public final String getSelectedItem() {
        return selected < 0 ? null : items.get(selected);
    }

    /** -1 for none. */
    public final void setSelected(int index) {
        selected = index >= 0 && index < items.size() ? index : -1;
        if (selected < 0) return;
        if (selected * ROW < scroll) scrollTo(selected * ROW);
        else if ((selected + 1) * ROW > scroll + height - 2) scrollTo((selected + 1) * ROW - height + 2);
    }

    private float hidden() {
        return Math.max(0, items.size() * ROW - height + 2);
    }

    private void scrollTo(float to) {
        scroll = Math.max(0, Math.min(hidden(), to));
    }

    private float barHeight() {
        return Math.max(8, height * height / Math.max(height, items.size() * ROW));
    }

    @Override
    protected void render(int mouseX, int mouseY, float partialTicks) {
        box(false, false);
        boolean over = isHovered(mouseX, mouseY) && isEnabled();
        RenderAPI.enableScissor((int) x, (int) Math.ceil(y + 1), (int) width, (int) (height - 2));
        for (int i = (int) (scroll / ROW); i < items.size() && i * ROW - scroll < height; i++) {
            float ry = y + 1 + i * ROW - scroll;
            boolean lit = over && mouseY >= ry && mouseY < ry + ROW;
            if (i == selected) RenderAPI.drawRect(x + 1, ry, width - 2, ROW, 0x805599FF);
            else if (lit) RenderAPI.drawRect(x + 1, ry, width - 2, ROW, 0x30FFFFFF);
            RenderAPI.drawString(fit(items.get(i), width - 12), x + 5, ry + 3.5f, isEnabled() ? TEXT : DIM);
        }
        RenderAPI.disableScissor();
        if (hidden() > 0) {
            float h = barHeight();
            RenderAPI.drawRoundedRect(x + width - 4, y + (height - h) * scroll / hidden(), 3, h, 1.5f, grabbed >= 0 ? ACCENT : DIM);
        }
    }

    @Override
    protected void mouseClicked(int mouseX, int mouseY, int button) {
        grabbed = -1;
        if (button != 0) return;
        if (hidden() > 0 && mouseX >= x + width - 6) {
            float top = y + (height - barHeight()) * scroll / hidden();
            grabbed = mouseY >= top && mouseY < top + barHeight() ? mouseY - top : barHeight() / 2;
            mouseDragged(mouseX, mouseY, button);
            return;
        }
        int i = (int) ((mouseY - y - 1 + scroll) / ROW);
        if (i < 0 || i >= items.size()) return;
        selected = i;
        if (onSelect != null) onSelect.accept(i);
    }

    @Override
    protected void mouseDragged(int mouseX, int mouseY, int button) {
        float way = height - barHeight();
        if (grabbed >= 0 && way > 0) scrollTo((mouseY - grabbed - y) / way * hidden());
    }

    @Override
    protected void mouseReleased(int mouseX, int mouseY, int button) {
        grabbed = -1;
    }

    @Override
    protected boolean mouseScrolled(int mouseX, int mouseY, int amount) {
        scrollTo(scroll - amount * ROW * 2);
        return true;
    }
}
