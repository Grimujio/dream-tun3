package com.tunshi.game;

import android.annotation.SuppressLint;
import android.app.AlertDialog;
import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import org.libsdl.app.SDLActivity;

public class TunshiActivity extends SDLActivity {
    // Mirrors touchSizeMinimum / touchSizeMaximum / touchSizeStep in touch_controls.hpp.
    private static final int SIZE_MINIMUM = 60;
    private static final int SIZE_MAXIMUM = 150;
    private static final int SIZE_STEP = 5;
    private static final int SCALE_FIT = 0;
    private static final int SCALE_STRETCH = 1;

    // Every request is applied by the native main loop between frames.
    private static native void nativePreviewGameSettings(int buttons, int pad, boolean stretch);
    private static native void nativeApplyGameSettings(int buttons, int pad, boolean vibration, boolean hard,
            boolean stretch);
    private static native void nativeCancelGameSettings();
    private static native void nativeBeginLayoutEdit();

    public void playTouchFeedback() {
        runOnUiThread(() -> {
            if (hasWindowFocus()) {
                getWindow().getDecorView().performHapticFeedback(
                        android.view.HapticFeedbackConstants.KEYBOARD_TAP);
            }
        });
    }

    // Runs on the SDL thread; the panel itself is built on the UI thread and this returns at once.
    public void showGameSettings(int buttons, int pad, boolean vibration, boolean hard, boolean stretch) {
        runOnUiThread(() -> showPanel(buttons, pad, vibration, hard, stretch));
    }

    private void showPanel(int buttons, int pad, boolean vibration, boolean hard, boolean stretch) {
        Context context = TunshiActivity.this;
        LinearLayout rows = new LinearLayout(context);
        rows.setOrientation(LinearLayout.VERTICAL);
        int padding = dp(context, 16);
        rows.setPadding(padding * 2, padding, padding * 2, 0);

        // Every change under the panel is previewed at once; nothing is saved until "保存".
        Preview preview = new Preview();

        addSection(context, rows, "操作");
        Stepper buttonSize = addStepper(context, rows, "按键大小", sizes(), "%", (buttons - SIZE_MINIMUM) / SIZE_STEP,
                preview);
        Stepper padSize = addStepper(context, rows, "方向键大小", sizes(), "%", (pad - SIZE_MINIMUM) / SIZE_STEP,
                preview);
        // "调整" closes the panel before the steppers and the dialog exist; both are bound later.
        Runnable[] placeKeys = new Runnable[1];
        AlertDialog[] shown = new AlertDialog[1];
        addButton(context, rows, "按键位置", "调整", () -> placeKeys[0].run());

        addSection(context, rows, "游戏");
        Stepper scale = addStepper(context, rows, "画面缩放", new String[] {"适应高度", "拉伸铺满"}, "",
                stretch ? SCALE_STRETCH : SCALE_FIT, preview);
        Stepper vibrationSwitch = addStepper(context, rows, "按键震动", new String[] {"已关闭", "已开启"}, "",
                vibration ? 1 : 0, null);
        Stepper difficulty = addStepper(context, rows, "困难难度", new String[] {"简单", "困难"}, "", hard ? 1 : 0,
                null);
        preview.buttonSize = buttonSize;
        preview.padSize = padSize;
        preview.scale = scale;
        Runnable save = () -> nativeApplyGameSettings(buttonSize.value(), padSize.value(),
                vibrationSwitch.index() == 1, difficulty.index() == 1, scale.index() == SCALE_STRETCH);
        // Placing keys hides the panel at once and keeps what was already set in it, so
        // reopening it later shows the same values instead of the saved ones.
        placeKeys[0] = () -> {
            if (shown[0] != null) {
                shown[0].dismiss();
            }
            save.run();
            nativeBeginLayoutEdit();
        };

        ScrollView scroll = new ScrollView(context);
        scroll.addView(rows);

        AlertDialog panel = new AlertDialog.Builder(context, android.R.style.Theme_Material_Dialog_Alert)
                .setTitle("游戏设置")
                .setView(scroll)
                .setPositiveButton("保存", (dialog, which) -> save.run())
                // The back key and a tap outside cancel as well.
                .setOnCancelListener(dialog -> nativeCancelGameSettings())
                .setNegativeButton("取消", (dialog, which) -> nativeCancelGameSettings())
                .show();
        shown[0] = panel;
        // A see-through sheet: the controls behind stay readable while their size is previewed.
        android.view.Window window = panel.getWindow();
        if (window != null) {
            window.setDimAmount(0.15f);
            android.graphics.drawable.GradientDrawable sheet = new android.graphics.drawable.GradientDrawable();
            sheet.setColor(0xB01E1E1E);
            sheet.setCornerRadius(dp(context, 12));
            window.setBackgroundDrawable(sheet);
        }
    }

    // Shows the sizes and the picture mode behind the panel while they are being changed.
    private static final class Preview implements Runnable {
        Stepper buttonSize;
        Stepper padSize;
        Stepper scale;

        @Override
        public void run() {
            // Rows report while they are being built; wait until all three exist.
            if (scale == null) {
                return;
            }
            nativePreviewGameSettings(buttonSize.value(), padSize.value(), scale.index() == SCALE_STRETCH);
        }
    }

    private static String[] sizes() {
        String[] values = new String[(SIZE_MAXIMUM - SIZE_MINIMUM) / SIZE_STEP + 1];
        for (int index = 0; index < values.length; index++) {
            values[index] = String.valueOf(SIZE_MINIMUM + index * SIZE_STEP);
        }
        return values;
    }

    private static void addSection(Context context, LinearLayout rows, String title) {
        TextView label = new TextView(context);
        label.setText(title);
        label.setTextColor(0xFFFFD35F);
        label.setPadding(0, dp(context, 12), 0, dp(context, 2));
        rows.addView(label);
    }

    // One value out of a fixed list, changed with the buttons on both sides.
    private static final class Stepper {
        final String[] values;
        final String unit;
        final Runnable changed;
        final TextView readout;
        final Button previous;
        final Button next;
        int index;

        Stepper(String[] values, String unit, int index, Runnable changed, TextView readout, Button previous,
                Button next) {
            this.values = values;
            this.unit = unit;
            this.index = Math.max(0, Math.min(values.length - 1, index));
            this.changed = changed;
            this.readout = readout;
            this.previous = previous;
            this.next = next;
        }

        int index() {
            return index;
        }

        int value() {
            return Integer.parseInt(values[index]);
        }

        void moveTo(int target) {
            index = Math.max(0, Math.min(values.length - 1, target));
            readout.setText(values[index] + unit);
            // A two-value row wraps around; a longer list stops at its ends.
            boolean wraps = values.length == 2;
            previous.setEnabled(wraps || index > 0);
            next.setEnabled(wraps || index < values.length - 1);
            previous.setAlpha(previous.isEnabled() ? 1f : 0.35f);
            next.setAlpha(next.isEnabled() ? 1f : 0.35f);
            if (changed != null) {
                changed.run();
            }
        }

        void step(int direction) {
            if (values.length == 2) {
                // Both buttons switch a two-value row.
                moveTo(1 - index);
            } else {
                moveTo(index + direction);
            }
        }
    }

    private static Stepper addStepper(Context context, LinearLayout rows, String title, String[] values, String unit,
            int index, Runnable changed) {
        LinearLayout row = new LinearLayout(context);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, dp(context, 6), 0, 0);
        TextView label = new TextView(context);
        label.setText(title);
        label.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView readout = new TextView(context);
        readout.setGravity(Gravity.CENTER);
        readout.setTextColor(0xFFFFD35F);
        LinearLayout.LayoutParams readoutLayout =
                new LinearLayout.LayoutParams(dp(context, 84), ViewGroup.LayoutParams.WRAP_CONTENT);
        readoutLayout.gravity = Gravity.CENTER_VERTICAL;
        readout.setLayoutParams(readoutLayout);

        Button previous = arrowButton(context, "‹");
        Button next = arrowButton(context, "›");
        Stepper stepper = new Stepper(values, unit, index, changed, readout, previous, next);
        // Tapping steps once; holding keeps stepping.
        holdToRepeat(previous, () -> stepper.step(-1));
        holdToRepeat(next, () -> stepper.step(1));

        row.addView(label);
        row.addView(previous);
        row.addView(readout);
        row.addView(next);
        rows.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        stepper.moveTo(stepper.index);
        return stepper;
    }

    private static void addButton(Context context, LinearLayout rows, String title, String caption, Runnable action) {
        LinearLayout row = new LinearLayout(context);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, dp(context, 6), 0, 0);
        TextView label = new TextView(context);
        label.setText(title);
        label.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        Button button = new Button(context);
        button.setText(caption);
        button.setAllCaps(false);
        button.setMinWidth(0);
        button.setMinimumWidth(0);
        button.setPadding(dp(context, 12), 0, dp(context, 12), 0);
        button.setLayoutParams(new LinearLayout.LayoutParams(
                dp(context, 84) + dp(context, 48), ViewGroup.LayoutParams.WRAP_CONTENT));
        button.setOnClickListener(view -> action.run());
        row.addView(label);
        row.addView(button);
        rows.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private static Button arrowButton(Context context, String glyph) {
        Button button = new Button(context);
        button.setText(glyph);
        button.setTextSize(22);
        button.setAllCaps(false);
        button.setMinWidth(0);
        button.setMinimumWidth(0);
        button.setPadding(0, 0, 0, 0);
        button.setLayoutParams(new LinearLayout.LayoutParams(dp(context, 52), ViewGroup.LayoutParams.WRAP_CONTENT));
        return button;
    }

    @SuppressLint("ClickableViewAccessibility")
    private static void holdToRepeat(Button button, Runnable step) {
        Handler handler = new Handler(Looper.getMainLooper());
        Runnable repeat = new Runnable() {
            @Override
            public void run() {
                if (!button.isEnabled()) {
                    return;
                }
                step.run();
                handler.postDelayed(this, 70);
            }
        };
        button.setOnTouchListener((view, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    view.setPressed(true);
                    if (button.isEnabled()) {
                        step.run();
                        handler.postDelayed(repeat, 400);
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    view.setPressed(false);
                    handler.removeCallbacks(repeat);
                    return true;
                default:
                    return false;
            }
        });
    }

    private static int dp(Context context, int value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {
            "SDL3",
            "main"
        };
    }
}
