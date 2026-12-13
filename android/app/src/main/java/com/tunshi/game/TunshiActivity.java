package com.tunshi.game;

import org.libsdl.app.SDLActivity;

public class TunshiActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] {
            "SDL3",
            "main"
        };
    }
}
