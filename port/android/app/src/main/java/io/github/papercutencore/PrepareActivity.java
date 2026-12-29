package io.github.papercutencore;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

/**
 * What the home screen starts. After an install or an update the app's texts and scripts have to be written out first, which
 * takes a slow phone a good while: this shows that something is happening. Every other time it goes straight to the game.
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

    private void show() {
        float density = getResources().getDisplayMetrics().density;
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setGravity(Gravity.CENTER);
        page.setBackgroundColor(Color.rgb(16, 27, 71));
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
