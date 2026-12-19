package com.aya.mobile;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

public final class AyaActivity extends Activity implements SurfaceHolder.Callback, Choreographer.FrameCallback {
    private static final int OPEN_PLACE_REQUEST = 41;
    static { System.loadLibrary("AyaMobile"); }

    private SurfaceView view;
    private boolean surfaceReady;
    private boolean resumed;
    private float lastX, lastY;
    private boolean dragging;
    private ScaleGestureDetector scaleDetector;
    private float pendingScale = 1.0f;

    private static native boolean nativeCreateRenderer(android.view.Surface surface);
    private static native void nativeResizeRenderer(int width, int height);
    private static native void nativeRenderFrame(long frameTimeNanos);
    private static native void nativeDestroyRenderer();
    private static native void nativeShutdownGame();
    private static native String nativeOpenPlace(String absolutePath);
    private static native void nativeTouch(float deltaX, float deltaY, float zoomFactor);

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        FrameLayout root = new FrameLayout(this);
        view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));

        Button open = new Button(this);
        open.setText("Open place");
        FrameLayout.LayoutParams buttonParams = new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        buttonParams.gravity = android.view.Gravity.TOP | android.view.Gravity.END;
        root.addView(open, buttonParams);
        open.setOnClickListener(v -> openPlacePicker());

        scaleDetector = new ScaleGestureDetector(this, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
            @Override public boolean onScale(ScaleGestureDetector detector) {
                pendingScale *= detector.getScaleFactor();
                return true;
            }
        });
        view.setOnTouchListener(this::handleTouch);
        setContentView(root);
        if (getIntent() != null) handleOpenIntent(getIntent());
    }

    private void openPlacePicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {
            "application/octet-stream", "application/x-roblox", "application/xml", "text/xml"
        });
        startActivityForResult(intent, OPEN_PLACE_REQUEST);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == OPEN_PLACE_REQUEST && resultCode == RESULT_OK && data != null)
            importPlace(data.getData());
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        handleOpenIntent(intent);
    }

    private void handleOpenIntent(Intent intent) {
        if (Intent.ACTION_VIEW.equals(intent.getAction())) importPlace(intent.getData());
    }

    private void importPlace(Uri uri) {
        if (uri == null) return;
        File cached = null;
        try (InputStream input = getContentResolver().openInputStream(uri)) {
            if (input == null) throw new IllegalStateException("Android could not open that file");
            cached = File.createTempFile("aya-place-", ".rbxl", getCacheDir());
            try (FileOutputStream output = new FileOutputStream(cached)) {
                byte[] buffer = new byte[64 * 1024];
                int count;
                long total = 0;
                while ((count = input.read(buffer)) != -1) {
                    total += count;
                    if (total > 512L * 1024L * 1024L)
                        throw new IllegalArgumentException("Place files larger than 512 MB are not supported");
                    output.write(buffer, 0, count);
                }
            }
            String error = nativeOpenPlace(cached.getAbsolutePath());
            if (error != null && !error.isEmpty()) toast(error);
            else toast("Place loaded into Aya's game data");
        } catch (Exception e) {
            toast("Could not open place: " + e.getMessage());
        } finally {
            if (cached != null) cached.delete();
        }
    }

    private void toast(String message) {
        Toast.makeText(this, message, Toast.LENGTH_LONG).show();
    }

    private boolean handleTouch(View ignored, MotionEvent event) {
        scaleDetector.onTouchEvent(event);
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            lastX = event.getX(); lastY = event.getY(); dragging = true;
        } else if (action == MotionEvent.ACTION_MOVE && dragging && !scaleDetector.isInProgress()) {
            float x = event.getX(), y = event.getY();
            nativeTouch(x - lastX, y - lastY, 1.0f);
            lastX = x; lastY = y;
        } else if (action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_UP ||
                   action == MotionEvent.ACTION_CANCEL) {
            if (Math.abs(pendingScale - 1.0f) > 0.001f) nativeTouch(0, 0, pendingScale);
            pendingScale = 1.0f;
            dragging = false;
        }
        return true;
    }

    @Override protected void onResume() {
        super.onResume(); resumed = true;
        if (surfaceReady) Choreographer.getInstance().postFrameCallback(this);
    }
    @Override protected void onPause() {
        resumed = false;
        Choreographer.getInstance().removeFrameCallback(this);
        super.onPause();
    }
    @Override public void surfaceCreated(SurfaceHolder holder) {
        surfaceReady = nativeCreateRenderer(holder.getSurface());
        if (surfaceReady && resumed) Choreographer.getInstance().postFrameCallback(this);
    }
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        nativeResizeRenderer(width, height);
    }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        surfaceReady = false;
        Choreographer.getInstance().removeFrameCallback(this);
        nativeDestroyRenderer();
    }
    @Override protected void onDestroy() {
        Choreographer.getInstance().removeFrameCallback(this);
        nativeShutdownGame();
        super.onDestroy();
    }
    @Override public void doFrame(long frameTimeNanos) {
        if (!resumed || !surfaceReady) return;
        nativeRenderFrame(frameTimeNanos);
        Choreographer.getInstance().postFrameCallback(this);
    }
}
