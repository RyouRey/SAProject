package com.nvidia.devtech;

import android.app.Activity;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLSurface;
import android.os.Bundle;
import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.ByteBuffer;

/**
 * Jembatan antara libGTASA.so dan Android (pola NVIDIA NvEvent).
 *
 * Kontrak dari source decompile (src/OSWrapper/OS_AND/BUILD/jnilibs/nv_event/nv_event.cpp):
 *  - JNI_OnLoad libGTASA mendaftarkan 13 method native di bawah (RegisterNatives): nama & signature harus persis.
 *  - Native memanggil balik: InitEGLAndGLES2(I)Z, makeCurrent()Z, unMakeCurrent()Z, swapBuffers()Z, finish()V,
 *    loadFile, loadTexture, getOrientation()I, getSupportPauseResume()Z.
 *  - init(false) menjalankan NVEventAppInit lalu membuat thread utama game. Grafis dibuat saat event RESUME pertama
 *    (native memanggil InitEGLAndGLES2 dari thread-nya), jadi resumeEvent() baru dikirim setelah surface ada.
 *  - pauseEvent() memblok Java sampai native selesai menangani pause (aman untuk melepas surface sesudahnya).
 */
public class NvEventQueueActivity extends Activity implements SurfaceHolder.Callback {
    private static final String TAG = "NvEvent";

    // ---- native (didaftarkan oleh JNI_OnLoad libGTASA) ----
    public native boolean init(boolean doInitGraphics);
    public native boolean touchEvent(int action, int x, int y, MotionEvent event);
    public native boolean multiTouchEvent(int action, int count, int x1, int y1, int x2, int y2, MotionEvent event);
    public native boolean multiTouchEvent4(int action, int count, int x1, int y1, int x2, int y2, int x3, int y3,
                                           int x4, int y4, MotionEvent event);
    public native boolean keyEvent(int action, int keyCode, int unicodeChar, int metaState, KeyEvent event);
    public native boolean accelerometerEvent(float x, float y, float z);
    public native void cleanup();
    public native void setWindowSize(int w, int h);
    public native void quitAndWait();
    public native void resumeEvent();
    public native void pauseEvent();
    public native void imeClosed();
    public native void lowMemoryEvent();
    // Java_com_nvidia_devtech_NvEventQueueActivity_jniNvAPKInit
    public native void jniNvAPKInit(AssetManager assetManager);

    // ---- data untuk loadFile / loadTexture (field dibaca native lewat GetFieldID) ----
    public static class RawData {
        public byte[] data;
        public int length;
    }

    public static class RawTexture {
        public byte[] data;
        public int width;
        public int height;
    }

    protected SurfaceView view;
    private SurfaceHolder holder;
    private volatile boolean surfaceReady;
    private boolean activityResumed;
    private boolean nativeResumed;
    private boolean nativeStarted;
    private Thread pauseThread;

    // EGL: konteks dibuat sekali dan dipertahankan; surface dibuat ulang setiap jendela berganti
    private final Object eglLock = new Object();
    private EGLDisplay eglDisplay = EGL14.EGL_NO_DISPLAY;
    private EGLConfig eglConfig;
    private EGLContext eglContext = EGL14.EGL_NO_CONTEXT;
    private EGLSurface eglSurface = EGL14.EGL_NO_SURFACE;
    protected int glesVersion;

    // ---- diagnosa: tercatat di log dengan tag NvEvent ----
    private volatile int swaps, swapsFailed, makeCurrentCalls;
    private volatile long firstSwapTime;
    private Thread heartbeat;

    private void startHeartbeat() {
        heartbeat = new Thread(() -> {
            int last = 0;
            while (!Thread.currentThread().isInterrupted()) {
                try {
                    Thread.sleep(5000);
                } catch (InterruptedException e) {
                    return;
                }
                int now = swaps;
                Log.i(TAG, "detak: " + (now - last) / 5 + " frame/detik, total frame " + now + ", swap gagal "
                    + swapsFailed + ", makeCurrent " + makeCurrentCalls + ", aktif=" + activityResumed
                    + " surface=" + surfaceReady + " native=" + nativeResumed);
                last = now;
            }
        }, "NvHeartbeat");
        heartbeat.setDaemon(true);
        heartbeat.start();
    }

    /** Dipanggil subclass setelah library dimuat: menyiapkan tampilan dan menjalankan thread game. */
    protected void startNative() {
        view = new SurfaceView(this);
        holder = view.getHolder();
        holder.addCallback(this);
        view.setFocusable(true);
        view.setFocusableInTouchMode(true);
        setContentView(view);
        view.requestFocus();

        jniNvAPKInit(getAssets());
        nativeStarted = init(false);
        Log.i(TAG, "init native: " + nativeStarted);
        startHeartbeat();
    }

    // ---- lifecycle ----
    @Override
    protected void onResume() {
        super.onResume();
        Log.i(TAG, "onResume");
        activityResumed = true;
        updateNativeState();
    }

    @Override
    protected void onPause() {
        Log.i(TAG, "onPause");
        activityResumed = false;
        updateNativeState();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        if (nativeStarted) {
            quitAndWait();
            cleanup();
            nativeStarted = false;
        }
        destroyEgl();
        super.onDestroy();
    }

    @Override
    public void onLowMemory() {
        super.onLowMemory();
        if (nativeStarted) lowMemoryEvent();
    }

    /** Native berjalan hanya saat activity aktif dan surface tersedia. */
    private void updateNativeState() {
        if (!nativeStarted) return;
        boolean want = activityResumed && surfaceReady;
        if (want && !nativeResumed) {
            nativeResumed = true;
            Log.i(TAG, "kirim resume ke native");
            resumeEvent();
        } else if (!want && nativeResumed) {
            nativeResumed = false;
            // pauseEvent() memblok sampai native menangani pause. Saat game sedang memuat, native bisa lama tidak
            // memeriksa event: dijalankan di thread lain supaya layar tidak "tidak merespons" (ANR).
            final long t = System.currentTimeMillis();
            Log.i(TAG, "kirim pause ke native");
            pauseThread = new Thread(() -> {
                pauseEvent();
                Log.i(TAG, "pause ditangani native dalam " + (System.currentTimeMillis() - t) + " ms");
            }, "NvPause");
            pauseThread.start();
        }
    }

    // ---- surface ----
    @Override
    public void surfaceCreated(SurfaceHolder h) {
    }

    @Override
    public void surfaceChanged(SurfaceHolder h, int format, int width, int height) {
        Log.i(TAG, "surfaceChanged " + width + "x" + height);
        if (nativeStarted) setWindowSize(width, height);
        surfaceReady = true;
        updateNativeState();
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder h) {
        Log.i(TAG, "surfaceDestroyed");
        surfaceReady = false;
        updateNativeState(); // pause dulu, baru surface EGL dilepas
        Thread p = pauseThread;
        if (p != null) {
            try {
                p.join(4000); // tunggu native berhenti menggambar, paling lama 4 detik
            } catch (InterruptedException ignored) {
            }
            if (p.isAlive()) Log.w(TAG, "native belum menangani pause setelah 4 detik, surface tetap dilepas");
        }
        synchronized (eglLock) {
            releaseSurface();
        }
    }

    // ---- EGL, dipanggil dari thread native ----
    public boolean InitEGLAndGLES2(int version) {
        Log.i(TAG, "InitEGLAndGLES2(" + version + ") dari thread " + Thread.currentThread().getName());
        synchronized (eglLock) {
            if (!surfaceReady) {
                Log.w(TAG, "InitEGLAndGLES2: surface belum ada");
                return false;
            }
            if (eglDisplay == EGL14.EGL_NO_DISPLAY) {
                eglDisplay = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
                int[] ver = new int[2];
                if (!EGL14.eglInitialize(eglDisplay, ver, 0, ver, 1)) {
                    Log.e(TAG, "eglInitialize gagal");
                    eglDisplay = EGL14.EGL_NO_DISPLAY;
                    return false;
                }
            }
            if (eglContext == EGL14.EGL_NO_CONTEXT) {
                // ES 3 dulu (mod shader memakai GLSL ES 3), kalau tidak ada turun ke ES 2
                for (int es : new int[]{3, 2}) {
                    eglConfig = chooseConfig(es);
                    if (eglConfig == null) continue;
                    int[] attr = {EGL14.EGL_CONTEXT_CLIENT_VERSION, es, EGL14.EGL_NONE};
                    eglContext = EGL14.eglCreateContext(eglDisplay, eglConfig, EGL14.EGL_NO_CONTEXT, attr, 0);
                    if (eglContext != EGL14.EGL_NO_CONTEXT) {
                        glesVersion = es;
                        break;
                    }
                }
                if (eglContext == EGL14.EGL_NO_CONTEXT) {
                    Log.e(TAG, "eglCreateContext gagal");
                    return false;
                }
                Log.i(TAG, "EGL siap, OpenGL ES " + glesVersion);
            }
            releaseSurface();
            Surface s = holder.getSurface();
            eglSurface = EGL14.eglCreateWindowSurface(eglDisplay, eglConfig, s, new int[]{EGL14.EGL_NONE}, 0);
            if (eglSurface == EGL14.EGL_NO_SURFACE) {
                Log.e(TAG, "eglCreateWindowSurface gagal: 0x" + Integer.toHexString(EGL14.eglGetError()));
                return false;
            }
            Log.i(TAG, "surface EGL dibuat");
            return true;
        }
    }

    private EGLConfig chooseConfig(int es) {
        int renderable = es >= 3 ? 0x40 /* EGL_OPENGL_ES3_BIT_KHR */ : EGL14.EGL_OPENGL_ES2_BIT;
        int[][] tries = {
            {8, 8, 8, 8, 24, 8},
            {8, 8, 8, 0, 24, 8},
            {5, 6, 5, 0, 16, 8},
            {5, 6, 5, 0, 16, 0},
        };
        for (int[] t : tries) {
            int[] attr = {
                EGL14.EGL_RED_SIZE, t[0], EGL14.EGL_GREEN_SIZE, t[1], EGL14.EGL_BLUE_SIZE, t[2],
                EGL14.EGL_ALPHA_SIZE, t[3], EGL14.EGL_DEPTH_SIZE, t[4], EGL14.EGL_STENCIL_SIZE, t[5],
                EGL14.EGL_RENDERABLE_TYPE, renderable, EGL14.EGL_SURFACE_TYPE, EGL14.EGL_WINDOW_BIT,
                EGL14.EGL_NONE};
            EGLConfig[] configs = new EGLConfig[1];
            int[] num = new int[1];
            if (EGL14.eglChooseConfig(eglDisplay, attr, 0, configs, 0, 1, num, 0) && num[0] > 0) return configs[0];
        }
        return null;
    }

    public boolean makeCurrent() {
        synchronized (eglLock) {
            makeCurrentCalls++;
            if (eglSurface == EGL14.EGL_NO_SURFACE) {
                Log.w(TAG, "makeCurrent tanpa surface, thread " + Thread.currentThread().getName());
                return false;
            }
            boolean ok = EGL14.eglMakeCurrent(eglDisplay, eglSurface, eglSurface, eglContext);
            if (!ok || makeCurrentCalls <= 3)
                Log.i(TAG, "makeCurrent " + ok + " (0x" + Integer.toHexString(EGL14.eglGetError()) + ") thread "
                    + Thread.currentThread().getName());
            return ok;
        }
    }

    public boolean unMakeCurrent() {
        synchronized (eglLock) {
            if (eglDisplay == EGL14.EGL_NO_DISPLAY) return false;
            return EGL14.eglMakeCurrent(eglDisplay, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
        }
    }

    public boolean swapBuffers() {
        // tanpa kunci: dipanggil tiap frame dari thread render; surface hanya dilepas setelah native di-pause
        EGLSurface s = eglSurface;
        if (s == EGL14.EGL_NO_SURFACE) {
            swapsFailed++;
            return false;
        }
        boolean ok = EGL14.eglSwapBuffers(eglDisplay, s);
        if (ok) {
            if (swaps++ == 0) {
                firstSwapTime = System.currentTimeMillis();
                Log.i(TAG, "frame pertama tampil, thread " + Thread.currentThread().getName());
            }
        } else if (swapsFailed++ < 5) {
            Log.w(TAG, "eglSwapBuffers gagal 0x" + Integer.toHexString(EGL14.eglGetError()));
        }
        return ok;
    }

    private void releaseSurface() {
        if (eglSurface != EGL14.EGL_NO_SURFACE) {
            EGL14.eglDestroySurface(eglDisplay, eglSurface);
            eglSurface = EGL14.EGL_NO_SURFACE;
        }
    }

    private void destroyEgl() {
        synchronized (eglLock) {
            releaseSurface();
            if (eglContext != EGL14.EGL_NO_CONTEXT) {
                EGL14.eglDestroyContext(eglDisplay, eglContext);
                eglContext = EGL14.EGL_NO_CONTEXT;
            }
            if (eglDisplay != EGL14.EGL_NO_DISPLAY) {
                EGL14.eglTerminate(eglDisplay);
                eglDisplay = EGL14.EGL_NO_DISPLAY;
            }
        }
    }

    public boolean getSupportPauseResume() {
        return true;
    }

    public int getOrientation() {
        return getWindowManager().getDefaultDisplay().getRotation();
    }

    /** File dari assets APK. */
    public RawData loadFile(String name) {
        RawData r = new RawData();
        try (InputStream in = getAssets().open(name)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            r.data = out.toByteArray();
        } catch (Exception e) {
            Log.w(TAG, "loadFile " + name + ": " + e);
            r.data = new byte[0];
        }
        r.length = r.data.length;
        return r;
    }

    /** Gambar dari assets APK sebagai RGBA 8888. */
    public RawTexture loadTexture(String name) {
        RawTexture t = new RawTexture();
        try (InputStream in = getAssets().open(name)) {
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inPreferredConfig = Bitmap.Config.ARGB_8888;
            o.inPremultiplied = false;
            Bitmap b = BitmapFactory.decodeStream(in, null, o);
            t.width = b.getWidth();
            t.height = b.getHeight();
            ByteBuffer bb = ByteBuffer.allocate(t.width * t.height * 4);
            b.copyPixelsToBuffer(bb); // ARGB_8888 di memori = R,G,B,A
            t.data = bb.array();
            b.recycle();
        } catch (Exception e) {
            Log.w(TAG, "loadTexture " + name + ": " + e);
            t.data = new byte[4];
            t.width = t.height = 1;
        }
        return t;
    }

    // ---- input ----
    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (!nativeStarted) return false;
        int count = e.getPointerCount();
        int x1 = (int) e.getX(0), y1 = (int) e.getY(0);
        int x2 = 0, y2 = 0;
        if (count > 1) {
            x2 = (int) e.getX(1);
            y2 = (int) e.getY(1);
        }
        // action mentah (dengan indeks pointer): native memeriksa ACTION_POINTER_UP (6) dan 0x106 sendiri
        return multiTouchEvent(e.getAction(), count, x1, y1, x2, y2, e);
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent e) {
        if (!nativeStarted || isSystemKey(keyCode)) return super.onKeyDown(keyCode, e);
        return keyEvent(e.getAction(), keyCode, e.getUnicodeChar(), e.getMetaState(), e);
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent e) {
        if (!nativeStarted || isSystemKey(keyCode)) return super.onKeyUp(keyCode, e);
        return keyEvent(e.getAction(), keyCode, e.getUnicodeChar(), e.getMetaState(), e);
    }

    private static boolean isSystemKey(int keyCode) {
        return keyCode == KeyEvent.KEYCODE_VOLUME_UP || keyCode == KeyEvent.KEYCODE_VOLUME_DOWN
            || keyCode == KeyEvent.KEYCODE_VOLUME_MUTE || keyCode == KeyEvent.KEYCODE_HOME;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
    }
}
