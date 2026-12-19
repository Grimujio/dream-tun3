package com.tunshi.game;

import android.view.HapticFeedbackConstants;
import org.libsdl.app.SDLActivity;

public class TunshiActivity extends SDLActivity {
    public void playTouchFeedback() {
        runOnUiThread(() -> {
            if (hasWindowFocus()) {
                getWindow().getDecorView().performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
            }
        });
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {
            "SDL3",
            "main"
        };
    }
}
