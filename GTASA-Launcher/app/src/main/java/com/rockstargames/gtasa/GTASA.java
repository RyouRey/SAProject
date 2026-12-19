package com.rockstargames.gtasa;

import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;

import com.nvidia.devtech.NvUtil;
import com.wardrumstudios.utils.WarAdMob;
import com.wardrumstudios.utils.WarMedia;
import com.wardrumstudios.utils.WarService;

import java.io.File;

/**
 * Launcher GTA SA buatan sendiri: memuat libGTASA.so (asli atau dari source decompile) lalu menjalankannya.
 * Nama kelas dan paket sengaja sama dengan aslinya, supaya folder data (Android/data, Android/obb) dan mod yang
 * mencari kelas ini tetap cocok.
 */
public class GTASA extends WarMedia {
    private static final String TAG = "GTASA";

    /**
     * Urutan muat: libGTASA dulu (libSCAnd & libOpenAL64 ikut dimuat otomatis sebagai dependensinya), lalu mod
     * yang ditanam di APK. Mod yang tidak ada di APK dilewati.
     */
    private static final String[] MOD_LIBS = {"LimitAdjustment", "ModernUI", "AML"};

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setupWindow();

        File files = getExternalFilesDir(null);
        if (files != null) files.mkdirs();
        String root = (files != null ? files.getAbsolutePath() : getFilesDir().getAbsolutePath()) + "/";
        NvUtil.getInstance().setAppLocalValue("STORAGE_ROOT", root);
        NvUtil.getInstance().setAppLocalValue("STORAGE_ROOT_BASE", Environment.getExternalStorageDirectory().getAbsolutePath());
        Log.i(TAG, "STORAGE_ROOT " + root + ", OBB " + FileGetArchiveName(1));

        System.loadLibrary("GTASA");
        String libDir = getApplicationInfo().nativeLibraryDir;
        for (String m : MOD_LIBS) {
            if (!new File(libDir, "lib" + m + ".so").exists()) continue;
            try {
                System.loadLibrary(m);
                Log.i(TAG, "mod dimuat: lib" + m + ".so");
            } catch (Throwable t) {
                Log.e(TAG, "gagal memuat lib" + m + ".so", t);
            }
        }

        new WarService().jniWarService();
        new WarAdMob().jniWarAdMob();
        startNative();
    }

    private void setupWindow() {
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= 28)
            w.getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        hideSystemUi();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemUi() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();
    }
}
