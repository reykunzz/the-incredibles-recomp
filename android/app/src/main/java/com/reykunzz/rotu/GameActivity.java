package com.reykunzz.rotu;

import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.widget.Toast;
import dev.encounter.aurora.AuroraSurface;
import java.util.ArrayList;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public class GameActivity extends SDLActivity {
    private ParcelFileDescriptor discPfd = null;
    private String[] launchArgs = new String[0];

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        ArrayList<String> args = new ArrayList<>();
        String discUriStr = getIntent().getStringExtra("disc_uri");
        String modulePath = getIntent().getStringExtra("module_path");

        if (discUriStr != null && !discUriStr.isEmpty()) {
            try {
                Uri uri = Uri.parse(discUriStr);
                discPfd = getContentResolver().openFileDescriptor(uri, "r");
                if (discPfd != null) {
                    args.add("--disc");
                    args.add("/proc/self/fd/" + discPfd.getFd());
                }
            } catch (Throwable t) {
                Toast.makeText(this, "Gagal buka RVZ: " + t.getMessage(), Toast.LENGTH_LONG).show();
            }
        }

        if (modulePath != null && !modulePath.isEmpty()) {
            args.add("--module");
            args.add(modulePath);
        }

        java.io.File dolFile = new java.io.File(getFilesDir(), "main.dol");
        if (dolFile.exists()) {
            args.add("--dol");
            args.add(dolFile.getAbsolutePath());
        }

        args.add("--log");
        args.add(new java.io.File(getFilesDir(), "rotu_boot.log").getAbsolutePath());

        launchArgs = args.toArray(new String[0]);

        try {
            super.onCreate(savedInstanceState);
            addLauncherOverlayButton();
        } catch (Throwable t) {
            Toast.makeText(this, "GameActivity crash: " + t.getClass().getSimpleName() + ": " + t.getMessage(), Toast.LENGTH_LONG).show();
            finish();
        }
    }

    private void addLauncherOverlayButton() {
        try {
            FrameLayout overlay = new FrameLayout(this);
            Button btn = new Button(this);
            btn.setText("← Launcher");
            btn.setAllCaps(false);
            btn.setTextColor(Color.WHITE);
            btn.setBackgroundColor(0x99222222);
            btn.setTextSize(12f);
            btn.setPadding(24, 8, 24, 8);
            btn.setOnClickListener(v -> returnToLauncher());
            FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.END
            );
            lp.topMargin = 16;
            lp.rightMargin = 16;
            overlay.addView(btn, lp);
            addContentView(overlay, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            ));
        } catch (Throwable ignored) {}
    }

    private void returnToLauncher() {
        Intent i = new Intent(this, MainActivity.class);
        i.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        startActivity(i);
        finish();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        returnToLauncher();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (discPfd != null) {
            try {
                discPfd.close();
            } catch (Throwable ignored) {}
            discPfd = null;
        }
    }

    @Override
    protected String[] getArguments() {
        return launchArgs;
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "rotu_host" };
    }

    @Override
    protected String getMainSharedObject() {
        return getContext().getApplicationInfo().nativeLibraryDir + "/librotu_host.so";
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new AuroraSurface(context);
    }
}
