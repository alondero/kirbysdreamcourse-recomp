package io.github.alondero.kdc;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.graphics.Insets;
import android.os.Build;
import android.view.View;
import android.view.WindowInsets;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.Spinner;
import android.widget.TextView;
import java.io.*;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.util.ArrayList;

public class ImportActivity extends Activity {
    static final String USA_ROM = "course.sfc";
    static final String JAPAN_ROM = "course-japan.sfc";
    private static final String USA_SHA256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b";
    private static final String JAPAN_SHA256 = "6c59767463e3d210dc24b5b341cc13b4972b07cec6ba70863b9a5c0af3b3b40a";
    private TextView message;
    private Spinner edition;
    private Button pick, play, settings;
    private final ArrayList<String> installed = new ArrayList<>();

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int margin = (int)(24 * getResources().getDisplayMetrics().density);
        box.setPadding(margin, margin, margin, margin);
        // Draw edge-to-edge on Android 15+, so pad the form out of the status
        // bar, nav bar and any portrait cutout instead of letting the first
        // line sit underneath the clock.
        box.setOnApplyWindowInsetsListener((v, insets) -> {
            int left, top, right, bottom;
            if (Build.VERSION.SDK_INT >= 30) {
                Insets bars = insets.getInsets(WindowInsets.Type.systemBars()
                        | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
                left = bars.left;
                top = bars.top;
                right = bars.right;
                bottom = bars.bottom;
            } else {
                left = insets.getSystemWindowInsetLeft();
                top = insets.getSystemWindowInsetTop();
                right = insets.getSystemWindowInsetRight();
                bottom = insets.getSystemWindowInsetBottom();
            }
            v.setPadding(margin + left, margin + top, margin + right, margin + bottom);
            return insets;
        });
        message = new TextView(this);
        message.setText("Choose a headerless Kirby’s Dream Course (USA) or Kirby Bowl (Japan) ROM.");
        box.addView(message);
        pick = new Button(this);
        pick.setText("Choose ROM");
        pick.setOnClickListener(v -> startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), 1));
        box.addView(pick);
        edition = new Spinner(this);
        edition.setContentDescription("Game edition");
        box.addView(edition);
        play = new Button(this);
        play.setText("Play");
        play.setOnClickListener(v -> prepareGame(null, false));
        box.addView(play);
        settings = new Button(this);
        settings.setText("Settings");
        settings.setOnClickListener(v -> prepareGame(null, true));
        box.addView(settings);
        resetControls(message.getText().toString());
        setContentView(box);
    }

    // The launcher UI reads resources through stdio in SDL's internal storage.
    private void installAssets(String path) throws IOException {
        String[] children = getAssets().list(path);
        File output = new File(getFilesDir(), path);
        if (children != null && children.length > 0) {
            Files.createDirectories(output.toPath());
            for (String child : children) installAssets(path + "/" + child);
        } else {
            try (InputStream input = getAssets().open(path)) {
                Files.copy(input, output.toPath(), StandardCopyOption.REPLACE_EXISTING);
            }
        }
    }

    private void prepareGame(Uri uri, boolean showLauncher) {
        final int position = edition.getSelectedItemPosition();
        final String selected = position >= 0 ? installed.get(position) : null;
        pick.setEnabled(false);
        edition.setEnabled(false);
        play.setEnabled(false);
        settings.setEnabled(false);
        message.setText(uri == null ? "Preparing game?" : "Checking ROM?");
        new Thread(() -> {
            try {
                final String rom = uri != null ? importRom(uri) : selected;
                if (rom == null) throw new IOException("Choose a ROM first.");
                installAssets("assets");
                runOnUiThread(() -> {
                    if (isFinishing() || isDestroyed()) return;
                    getPreferences(MODE_PRIVATE).edit().putString("edition", rom).apply();
                    resetControls("Choose a game edition.");
                    startActivity(new Intent(this, GameActivity.class)
                            .putExtra(GameActivity.ROM_FILE, rom)
                            .putExtra(GameActivity.SHOW_LAUNCHER, showLauncher));
                });
            } catch (Exception e) {
                runOnUiThread(() -> resetControls("Could not open game: " + e.getMessage()));
            }
        }, "Game preparation").start();
    }

    private void resetControls(String status) {
        message.setText(status);
        pick.setEnabled(true);
        installed.clear();
        ArrayList<String> labels = new ArrayList<>();
        if (new File(getFilesDir(), USA_ROM).isFile()) {
            installed.add(USA_ROM);
            labels.add("Kirby’s Dream Course (USA)");
        }
        if (new File(getFilesDir(), JAPAN_ROM).isFile()) {
            installed.add(JAPAN_ROM);
            labels.add("Kirby Bowl (Japan)");
        }
        ArrayAdapter<String> adapter = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, labels);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        edition.setAdapter(adapter);
        int saved = installed.indexOf(getPreferences(MODE_PRIVATE).getString("edition", USA_ROM));
        boolean hasRom = !installed.isEmpty();
        if (hasRom) edition.setSelection(Math.max(saved, 0));
        edition.setEnabled(installed.size() > 1);
        edition.setVisibility(hasRom ? android.view.View.VISIBLE : android.view.View.GONE);
        play.setEnabled(hasRom);
        settings.setEnabled(hasRom);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != 1 || result != RESULT_OK || data == null || data.getData() == null) return;
        prepareGame(data.getData(), false);
    }

    private String importRom(Uri uri) throws IOException, java.security.NoSuchAlgorithmException {
        File temp = null;
        try {
            temp = File.createTempFile("import-", ".tmp", getFilesDir());
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            try (InputStream input = getContentResolver().openInputStream(uri);
                 OutputStream output = new FileOutputStream(temp)) {
                if (input == null) throw new IOException("File unavailable");
                byte[] buffer = new byte[16384];
                int total = 0, count;
                while ((count = input.read(buffer)) != -1) {
                    total += count;
                    if (total > 1310720) throw new IOException("File exceeds the size of either supported ROM.");
                    digest.update(buffer, 0, count);
                    output.write(buffer, 0, count);
                }
            }
            StringBuilder hash = new StringBuilder();
            for (byte b : digest.digest()) hash.append(String.format("%02x", b & 255));
            String rom;
            if (USA_SHA256.contentEquals(hash)) rom = USA_ROM;
            else if (JAPAN_SHA256.contentEquals(hash)) rom = JAPAN_ROM;
            else throw new IOException("This file does not match either supported headerless ROM.");
            Files.move(temp.toPath(), new File(getFilesDir(), rom).toPath(),
                       StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            return rom;

        } finally {
            if (temp != null) temp.delete();
        }
    }
}
