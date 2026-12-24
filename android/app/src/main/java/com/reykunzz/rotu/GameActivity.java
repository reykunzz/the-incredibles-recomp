package com.reykunzz.rotu;

import android.content.Context;
import dev.encounter.aurora.AuroraSurface;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public class GameActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "rotu_host" };
    }

    @Override
    protected String getMainSharedObject() {
        return "librotu_host.so";
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new AuroraSurface(context);
    }
}
