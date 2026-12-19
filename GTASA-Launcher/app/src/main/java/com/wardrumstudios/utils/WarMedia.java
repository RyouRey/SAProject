package com.wardrumstudios.utils;

import android.app.ActivityManager;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.provider.Settings;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.WindowManager;

import java.io.File;
import java.util.Locale;

/**
 * Layanan sistem untuk game (war_media.cpp, ANDKeyboard.cpp). Semua method di sini dicari native lewat
 * GetMethodID pada kelas com/wardrumstudios/utils/WarMedia dan dipanggil pada objek activity.
 * Yang tidak dibutuhkan (film, cloud save, statistik, iklan) dibuat kosong dengan nilai aman.
 */
public class WarMedia extends WarBilling {
    private static final String TAG = "WarMedia";

    // ---- film (intro): belum diputar, game langsung lanjut ----
    public void PlayMovie(String file, float volume) {
    }

    public void PlayMovieInFile(String file, float volume, int offset, int length) {
    }

    public void PlayMovieInWindow(String file, int x, int y, int w, int h, float volume, int offset, int length,
                                  int looping, boolean inWindow) {
    }

    public void StopMovie() {
    }

    public void MovieSetSkippable(boolean skippable) {
    }

    public int IsMoviePlaying() {
        return 0;
    }

    public void MovieKeepAspectRatio(boolean keep) {
    }

    public void MovieSetText(String text, boolean displayNow, boolean isSubtitle) {
    }

    public void MovieDisplayText(boolean display) {
    }

    public void MovieClearText(boolean isSubtitle) {
    }

    public void MovieSetTextScale(int scale) {
    }

    // ---- file ----
    public boolean DeleteFile(String path) {
        return new File(path).delete();
    }

    public boolean FileRename(String oldPath, String newPath, int overwrite) {
        File dst = new File(newPath);
        if (dst.exists()) dst.delete();
        return new File(oldPath).renameTo(dst);
    }

    /** 0 = APK, 1 = OBB main, 2 = OBB patch (OSFileArchive). Native memotong path mulai dari "/Android". */
    public String FileGetArchiveName(int type) {
        if (type == 0) return getPackageResourcePath();
        String prefix = type == 1 ? "main." : "patch.";
        File dir = getObbDir();
        File[] files = dir != null ? dir.listFiles() : null;
        if (files != null)
            for (File f : files)
                if (f.getName().startsWith(prefix) && f.getName().endsWith(".obb")) return f.getAbsolutePath();
        return new File(dir, prefix + "8." + getPackageName() + ".obb").getAbsolutePath();
    }

    // ---- perangkat ----
    /** 0 Inggris, 1 Prancis, 2 Jerman, 3 Italia, 4 Spanyol, 5 Jepang, 6 Korea, 7 Swedia, 8 Norwegia, 9 Rusia. */
    public int GetDeviceLocale() {
        String l = Locale.getDefault().getLanguage();
        switch (l) {
            case "fr": return 1;
            case "de": return 2;
            case "it": return 3;
            case "es": return 4;
            case "ja": return 5;
            case "ko": return 6;
            case "sv": return 7;
            case "no": case "nb": case "nn": return 8;
            case "ru": return 9;
            default: return 0;
        }
    }

    /** bit 0: ponsel (bukan tablet), bit 1: prosesor multi-core, bit 6 ke atas: RAM dalam MB. */
    public int GetDeviceType() {
        boolean tablet = (getResources().getConfiguration().screenLayout
            & android.content.res.Configuration.SCREENLAYOUT_SIZE_MASK)
            >= android.content.res.Configuration.SCREENLAYOUT_SIZE_LARGE;
        int procs = Runtime.getRuntime().availableProcessors() > 1 ? 1 : 0;
        int memMB = GetTotalMemory();
        return (tablet ? 0 : 1) | (procs << 1) | (memMB << 6);
    }

    /** 1: punya layar sentuh. */
    public int GetDeviceInfo(int index) {
        if (index == 1) return getPackageManager().hasSystemFeature(PackageManager.FEATURE_TOUCHSCREEN) ? 1 : 0;
        return 0;
    }

    public String GetAndroidBuildinfo(int index) {
        String s;
        switch (index) {
            case 0: s = Build.MANUFACTURER; break;
            case 1: s = Build.PRODUCT; break;
            case 2: s = Build.MODEL; break;
            case 3: s = Build.HARDWARE; break;
            default: s = "UNKNOWN";
        }
        if (s == null) s = "UNKNOWN";
        return s.length() > 200 ? s.substring(0, 200) : s; // buffer native 256 byte
    }

    public String OBFU_GetDeviceID() {
        String id = Settings.Secure.getString(getContentResolver(), Settings.Secure.ANDROID_ID);
        return id != null ? id : "0";
    }

    public String GetAppId() {
        return getPackageName();
    }

    public int GetSpecialBuildType() {
        return 0;
    }

    public boolean isTV() {
        return getPackageManager().hasSystemFeature(PackageManager.FEATURE_LEANBACK);
    }

    private ActivityManager.MemoryInfo memInfo() {
        ActivityManager am = (ActivityManager) getSystemService(Context.ACTIVITY_SERVICE);
        ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
        am.getMemoryInfo(mi);
        return mi;
    }

    public int GetTotalMemory() {
        return (int) (memInfo().totalMem / (1024 * 1024));
    }

    public int GetAvailableMemory() {
        return (int) (memInfo().availMem / (1024 * 1024));
    }

    public int GetLowThreshhold() {
        return (int) (memInfo().threshold / (1024 * 1024));
    }

    public float GetScreenWidthInches() {
        DisplayMetrics dm = new DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(dm);
        int w = Math.max(dm.widthPixels, dm.heightPixels);
        return dm.xdpi > 0 ? w / dm.xdpi : 6f;
    }

    public void ScreenSetWakeLock(final boolean on) {
        runOnUiThread(() -> {
            if (on) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        });
    }

    public void VibratePhone(int ms) {
        try {
            Vibrator v = (Vibrator) getSystemService(Context.VIBRATOR_SERVICE);
            if (v == null || ms <= 0) return;
            if (Build.VERSION.SDK_INT >= 26) v.vibrate(VibrationEffect.createOneShot(ms, VibrationEffect.DEFAULT_AMPLITUDE));
            else v.vibrate(ms);
        } catch (Exception e) {
            Log.w(TAG, "VibratePhone: " + e);
        }
    }

    public void VibratePhoneEffect(int effect) {
        VibratePhone(30);
    }

    // ---- jaringan & layanan: tidak dipakai ----
    public boolean isNetworkAvailable() {
        return false;
    }

    public boolean isWiFiAvailable() {
        return false;
    }

    public boolean IsAppInstalled(String pkg) {
        try {
            getPackageManager().getPackageInfo(pkg, 0);
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    public void OpenLink(final String link) {
        runOnUiThread(() -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(link)));
            } catch (Exception e) {
                Log.w(TAG, "OpenLink: " + e);
            }
        });
    }

    public boolean ServiceAppCommand(String cmd, String args) {
        return false;
    }

    public int ServiceAppCommandValue(String cmd, String args) {
        return 0;
    }

    public boolean ServiceAppCommandInt(String cmd, int arg) {
        return false;
    }

    public void SendStatEvent(String event, boolean timed) {
    }

    public void SendStatEvent(String event, String key, String value, boolean timed) {
    }

    public void SendTimedStatEventEnd(String event) {
    }

    // ---- cloud save: tidak ada ----
    public void LoadAllGamesFromCloud() {
    }

    public String LoadGameFromCloud(int slot, byte[] data) {
        return "";
    }

    public void SaveGameToCloud(int slot, byte[] data, int size) {
    }

    public boolean IsCloudAvailable() {
        return false;
    }

    public boolean NewCloudSaveAvailable(int slot) {
        return false;
    }

    // ---- teks & keyboard: belum ada ----
    public void CreateTextBox(int id, int x, int y, int w, int h) {
    }

    public boolean ConvertToBitmap(byte[] data, int len) {
        return false;
    }

    public void ShowKeyboard(int show) {
    }

    public boolean IsKeyboardShown() {
        return false;
    }
}
