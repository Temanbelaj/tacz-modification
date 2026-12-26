package id.fathi.raybridge.client.gui;

import id.fathi.raybridge.config.RaybridgeConfig;
import id.fathi.raybridge.dlss.DlssManager;
import id.fathi.raybridge.dlss.DlssMode;
import id.fathi.raybridge.nativebridge.NativeRuntime;
import id.fathi.raybridge.render.FramePipeline;
import net.minecraft.client.gui.GuiGraphics;
import net.minecraft.client.gui.components.AbstractSliderButton;
import net.minecraft.client.gui.components.Button;
import net.minecraft.client.gui.components.CycleButton;
import net.minecraft.client.gui.screens.Screen;
import net.minecraft.network.chat.CommonComponents;
import net.minecraft.network.chat.Component;
import net.minecraftforge.common.ForgeConfigSpec;

import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.function.DoubleConsumer;

/** Menu pengaturan, dibuka lewat Mods > Raybridge > Config. */
public final class RaybridgeConfigScreen extends Screen {
    private static final int BUTTON_WIDTH = 170;
    private static final int ROW = 24;

    private final Screen parent;
    // Nilai slider baru disimpan saat menu ditutup: setiap perubahan ditulis Forge ke disk, dan menulis di setiap
    // gerakan mouse bisa bertabrakan dengan pemantau berkas konfigurasinya.
    private final Map<String, Runnable> pending = new LinkedHashMap<>();
    private int row;

    public RaybridgeConfigScreen(Screen parent) {
        super(Component.translatable("raybridge.config.title"));
        this.parent = parent;
    }

    @Override
    protected void init() {
        commit();
        row = 0;
        toggle("dlss", RaybridgeConfig.DLSS_ENABLED);
        toggle("rt", RaybridgeConfig.RT_ENABLED);
        dlssMode();
        slider("shadows", RaybridgeConfig.RT_SHADOWS, 0.0, 1.0);
        slider("mip_bias", RaybridgeConfig.MIP_BIAS_OFFSET, 0.0, 1.0);
        slider("ao", RaybridgeConfig.RT_AO, 0.0, 1.0);
        toggle("dynamic", RaybridgeConfig.DYNAMIC_RESOLUTION);
        slider("gi", RaybridgeConfig.RT_GI, 0.0, 2.0);
        intSlider("target_fps", RaybridgeConfig.TARGET_FPS, 30, 240);
        slider("reflections", RaybridgeConfig.RT_REFLECTIONS, 0.0, 1.0);
        toggle("shaderpack", RaybridgeConfig.ALLOW_WITH_SHADERPACK);
        intSlider("radius", RaybridgeConfig.RT_RADIUS, 2, 12);
        addRenderableWidget(Button.builder(CommonComponents.GUI_DONE, b -> onClose())
                .bounds(width / 2 - 100, height - 28, 200, 20).build());
    }

    /** Kolom kiri untuk DLSS, kolom kanan untuk ray tracing. */
    private int[] next() {
        int column = row % 2;
        int y = 36 + row / 2 * ROW;
        row++;
        return new int[] {width / 2 + (column == 0 ? -BUTTON_WIDTH - 5 : 5), y};
    }

    private static Component label(String key) {
        return Component.translatable("raybridge.config." + key);
    }

    private void toggle(String key, ForgeConfigSpec.BooleanValue option) {
        int[] at = next();
        addRenderableWidget(CycleButton.onOffBuilder(option.get())
                .create(at[0], at[1], BUTTON_WIDTH, 20, label(key), (button, value) -> option.set(value)));
    }

    private void dlssMode() {
        int[] at = next();
        DlssMode current = RaybridgeConfig.DLSS_MODE.get();
        // Sesuai pedoman NVIDIA, hanya mode yang disediakan DLSS untuk resolusi ini yang ditampilkan.
        boolean ready = minecraft != null && NativeRuntime.running() && NativeRuntime.report().dlssAvailable();
        List<DlssMode> modes = ready ? DlssManager.availableModes(minecraft.getWindow().getWidth(),
                minecraft.getWindow().getHeight()) : List.of(DlssMode.values());
        if (modes.isEmpty()) {
            modes = List.of(current);
        }
        CycleButton<DlssMode> button = CycleButton.<DlssMode>builder(mode -> Component.literal(mode.label()))
                .withValues(modes)
                .withInitialValue(modes.contains(current) ? current : modes.get(0))
                .create(at[0], at[1], BUTTON_WIDTH, 20, label("mode"),
                        (b, value) -> RaybridgeConfig.DLSS_MODE.set(value));
        addRenderableWidget(button);
    }

    private void slider(String key, ForgeConfigSpec.DoubleValue option, double min, double max) {
        int[] at = next();
        addRenderableWidget(new ValueSlider(at[0], at[1], key, option.get(), min, max, false,
                v -> pending.put(key, () -> option.set(v))));
    }

    private void intSlider(String key, ForgeConfigSpec.IntValue option, int min, int max) {
        int[] at = next();
        addRenderableWidget(new ValueSlider(at[0], at[1], key, option.get(), min, max, true,
                v -> pending.put(key, () -> option.set((int) Math.round(v)))));
    }

    @Override
    public void render(GuiGraphics graphics, int mouseX, int mouseY, float partialTick) {
        renderBackground(graphics);
        super.render(graphics, mouseX, mouseY, partialTick);
        graphics.drawCenteredString(font, title, width / 2, 14, 0xFFFFFF);
        String status = FramePipeline.get().status();
        graphics.drawCenteredString(font, font.plainSubstrByWidth(status, width - 20), width / 2, height - 42, 0xA0A0A0);
    }

    private void commit() {
        pending.values().forEach(Runnable::run);
        pending.clear();
    }

    @Override
    public void removed() {
        commit();
    }

    @Override
    public void onClose() {
        if (minecraft != null) {
            minecraft.setScreen(parent);
        }
    }

    private static final class ValueSlider extends AbstractSliderButton {
        private final String key;
        private final double min;
        private final double max;
        private final boolean integer;
        private final DoubleConsumer setter;

        ValueSlider(int x, int y, String key, double current, double min, double max, boolean integer,
                    DoubleConsumer setter) {
            super(x, y, BUTTON_WIDTH, 20, Component.empty(), (current - min) / (max - min));
            this.key = key;
            this.min = min;
            this.max = max;
            this.integer = integer;
            this.setter = setter;
            updateMessage();
        }

        private double current() {
            return min + (max - min) * value;
        }

        @Override
        protected void updateMessage() {
            String text = integer ? Long.toString(Math.round(current()))
                    : String.format(Locale.ROOT, "%.2f", current());
            setMessage(Component.empty().append(label(key)).append(": " + text));
        }

        @Override
        protected void applyValue() {
            setter.accept(current());
        }
    }
}
