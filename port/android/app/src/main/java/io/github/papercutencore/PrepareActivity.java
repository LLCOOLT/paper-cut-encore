package io.github.papercutencore;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.IOException;

/**
 * What the home screen starts. After an install or an update the app's texts and scripts have to be written out first, which
 * takes a slow phone a good while: this shows that something is happening. After a start that crashed before the game began it
 * shows the report (LastStart). Every other time it goes straight to the game.
 */
public class PrepareActivity extends Activity {
    private final Handler handler = new Handler(Looper.getMainLooper());
    private TextView count;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (!isTaskRoot()) {
            finish(); // (the game runs already: the home screen's icon only brings it back)
            return;
        }
        LastStart.watch(getApplicationContext());
        String report = LastStart.takeReport(this);
        if (report != null) {
            setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
            showReport(report);
            return;
        }
        prepare();
    }

    private void prepare() {
        if (PaperCutEncoreActivity.isUnpacked(this)) {
            startGame();
            return;
        }
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        show();
        final android.content.Context app = getApplicationContext();
        new Thread(() -> {
            PaperCutEncoreActivity.extractBundledAssets(app);
            handler.post(this::startGame);
        }, "unpack").start();
        tick();
    }

    @Override
    protected void onDestroy() {
        handler.removeCallbacksAndMessages(null);
        super.onDestroy();
    }

    private void startGame() {
        if (isFinishing() || isDestroyed()) {
            return;
        }
        startActivity(new Intent(this, PaperCutEncoreActivity.class));
        finish();
        overridePendingTransition(0, 0);
    }

    private void tick() {
        if (PaperCutEncoreActivity.unpackedFiles > 0) {
            count.setText(PaperCutEncoreActivity.unpackedFiles + " files");
        }
        handler.postDelayed(this::tick, 200);
    }

    private LinearLayout makePage() {
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setGravity(Gravity.CENTER);
        page.setBackgroundColor(Color.rgb(16, 27, 71));
        return page;
    }

    private void showReport(String report) {
        LinearLayout page = makePage();
        page.addView(text("Paper Cut Encore closed by itself last time", 22));
        page.addView(text("This report says what happened. You can send it to us on the Paper Cut Discord. Nothing is sent by itself.", 14));
        LinearLayout buttons = new LinearLayout(this);
        buttons.setGravity(Gravity.CENTER);
        buttons.addView(button("Send the report", () -> send(report)));
        buttons.addView(button("Copy", () -> ((ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE))
            .setPrimaryClip(ClipData.newPlainText("Paper Cut Encore", report))));
        buttons.addView(button("Start", this::prepare));
        page.addView(buttons);
        TextView words = text(report, 11);
        words.setGravity(Gravity.START);
        words.setTypeface(android.graphics.Typeface.MONOSPACE);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(words);
        page.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        setContentView(page);
    }

    private Button button(String words, Runnable does) {
        Button button = new Button(this);
        button.setText(words);
        button.setOnClickListener(view -> does.run());
        return button;
    }

    private void send(String report) {
        try {
            LastStart.write(ReportProvider.getFile(this), report);
            Intent intent = new Intent(Intent.ACTION_SEND).setType("text/plain")
                .putExtra(Intent.EXTRA_STREAM, ReportProvider.getAddress(this)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            intent.setClipData(ClipData.newRawUri("report", ReportProvider.getAddress(this)));
            startActivity(Intent.createChooser(intent, null));
        } catch (IOException | ActivityNotFoundException e) {
            android.util.Log.w("PaperCutEncore", "the report can't be sent", e); // (it can still be copied)
        }
    }

    private void show() {
        float density = getResources().getDisplayMetrics().density;
        LinearLayout page = makePage();
        page.addView(text("Paper Cut Encore", 28));
        page.addView(text("Getting ready. Only after an install or an update.", 16));
        ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setIndeterminate(true);
        page.addView(bar, new LinearLayout.LayoutParams((int) (280 * density), ViewGroup.LayoutParams.WRAP_CONTENT));
        count = text("", 14);
        page.addView(count);
        setContentView(page);
    }

    private TextView text(String words, int size) {
        TextView view = new TextView(this);
        view.setText(words);
        view.setTextSize(size);
        view.setTextColor(Color.WHITE);
        view.setGravity(Gravity.CENTER);
        int space = (int) (8 * getResources().getDisplayMetrics().density);
        view.setPadding(space, space, space, space);
        return view;
    }
}
