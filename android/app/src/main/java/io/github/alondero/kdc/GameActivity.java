package io.github.alondero.kdc;

import android.graphics.Insets;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.FrameLayout;
import java.io.File;
import org.libsdl.app.SDLActivity;

public class GameActivity extends SDLActivity implements InputManager.InputDeviceListener {
    static final String SHOW_LAUNCHER = "show_launcher";
    static final String ROM_FILE = "rom_file";
    private TouchController controls;
    private FrameLayout menuOverlay;
    private InputManager inputs;
    private boolean gameplayControlsVisible;
    private boolean editorDirectControls;
    private boolean portraitLayout;
    private int controlsLeft, controlsTop, controlsRight, controlsBottom;
    private int safeLeft, safeTop, safeRight, safeBottom;

    @Override protected String[] getLibraries() { return new String[]{"main"}; }
    @Override protected String[] getArguments() {
        String edition = getIntent().getStringExtra(ROM_FILE);
        String rom = new File(getFilesDir(), ImportActivity.JAPAN_ROM.equals(edition)
                ? ImportActivity.JAPAN_ROM : ImportActivity.USA_ROM).getAbsolutePath();
        if (getIntent().getBooleanExtra(SHOW_LAUNCHER, false)) return new String[]{"--launcher", rom};
        return new String[]{rom};
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK &&
                !event.isFromSource(InputDevice.SOURCE_GAMEPAD)) {
            if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) onBackPressed();
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override public void onBackPressed() {
        if (controls == null) {
            super.onBackPressed();
            return;
        }
        sendShortcut(editorDirectControls ? KeyEvent.KEYCODE_ESCAPE :
                gameplayControlsVisible ? KeyEvent.KEYCODE_MENU : KeyEvent.KEYCODE_ESCAPE);
    }

    private void sendShortcut(int key) {
        onNativeKeyDown(key);
        onNativeKeyUp(key);
    }

    // Called by the SDL thread at the host's launcher and gameplay boundaries.
    public void setGameplayControlsVisible(boolean visible) {
        runOnUiThread(() -> {
            if (controls == null || isFinishing()) return;
            gameplayControlsVisible = visible;
            updateControls();
        });
    }

    // Called by the SDL thread when direct editor touch input replaces the pad overlay.
    public void setEditorDirectControls(boolean active) {
        runOnUiThread(() -> {
            if (controls == null || isFinishing()) return;
            editorDirectControls = active;
            updateControls();
        });
    }

    // Called by the SDL thread with the portrait controls rectangle, or false
    // when landscape restores the default full-screen layout.
    public void setGameplayLayout(boolean portrait, int left, int top, int right, int bottom) {
        runOnUiThread(() -> {
            if (isFinishing()) return;
            portraitLayout = portrait;
            controlsLeft = left;
            controlsTop = top;
            controlsRight = right;
            controlsBottom = bottom;
            if (controls != null)
                controls.setPortraitLayout(portrait, left, top, right, bottom);
            updateMenuPadding();
        });
    }

    private void updateMenuPadding() {
        if (menuOverlay == null) return;
        menuOverlay.setPadding(safeLeft, portraitLayout ? controlsTop : safeTop,
                safeRight, safeBottom);
    }

    @Override protected void onDestroy() {
        super.onDestroy(); // SDL sends quit and waits for the game thread.
        // Each session needs fresh native globals. The import screen owns a separate process.
        if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid());
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mLayout == null) return;
        controls = new TouchController(this);
        mLayout.addView(controls, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
        if (portraitLayout)
            controls.setPortraitLayout(true, controlsLeft, controlsTop, controlsRight, controlsBottom);
        addMenuButton();
        inputs = getSystemService(InputManager.class);
        updateControls();
    }

    private void addMenuButton() {
        menuOverlay = new FrameLayout(this);
        menuOverlay.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                Insets safe = insets.getInsets(WindowInsets.Type.systemBars() |
                        WindowInsets.Type.systemGestures() | WindowInsets.Type.mandatorySystemGestures() |
                        WindowInsets.Type.tappableElement() | WindowInsets.Type.displayCutout());
                safeLeft = safe.left;
                safeTop = safe.top;
                safeRight = safe.right;
                safeBottom = safe.bottom;
            } else {
                safeLeft = insets.getSystemWindowInsetLeft();
                safeTop = insets.getSystemWindowInsetTop();
                safeRight = insets.getSystemWindowInsetRight();
                safeBottom = insets.getSystemWindowInsetBottom();
            }
            updateMenuPadding();
            return insets;
        });
        float density = getResources().getDisplayMetrics().density;
        Button menu = new Button(this);
        menu.setText("Menu");
        menu.setFocusable(false);
        menu.setAlpha(.85f);
        menu.setOnClickListener(v -> sendShortcut(KeyEvent.KEYCODE_MENU));
        FrameLayout.LayoutParams position = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, Math.round(48 * density), Gravity.TOP | Gravity.END);
        int margin = Math.round(8 * density);
        position.setMargins(margin, margin, margin, 0);
        menuOverlay.addView(menu, position);
        mLayout.addView(menuOverlay, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
    }

    @Override protected void onResume() {
        super.onResume();
        if (controls == null) return;
        inputs.registerInputDeviceListener(this, null);
        updateControls();
    }

    @Override protected void onPause() {
        if (controls != null) {
            inputs.unregisterInputDeviceListener(this);
            controls.release();
        }
        super.onPause();
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        if (!focused && controls != null) controls.release();
        super.onWindowFocusChanged(focused);
    }

    private void updateControls() {
        menuOverlay.setVisibility(gameplayControlsVisible && !editorDirectControls ? View.VISIBLE : View.GONE);
        if (!gameplayControlsVisible || editorDirectControls) {
            controls.release();
            controls.setVisibility(View.GONE);
            return;
        }
        for (int id : inputs.getInputDeviceIds()) {
            InputDevice device = inputs.getInputDevice(id);
            if (device != null && !device.isVirtual() &&
                    (device.supportsSource(InputDevice.SOURCE_GAMEPAD) ||
                     device.supportsSource(InputDevice.SOURCE_JOYSTICK))) {
                controls.release();
                controls.setVisibility(View.GONE);
                return;
            }
        }
        controls.setVisibility(View.VISIBLE);
    }

    @Override public void onInputDeviceAdded(int id) { updateControls(); }
    @Override public void onInputDeviceChanged(int id) { updateControls(); }
    @Override public void onInputDeviceRemoved(int id) { updateControls(); }
}
