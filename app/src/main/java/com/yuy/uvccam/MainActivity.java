package com.yuy.uvccam;

import android.os.Bundle;
import android.view.View;
import android.widget.Button;

import androidx.activity.EdgeToEdge;
import androidx.appcompat.app.AppCompatActivity;

import com.yuy.uvccamlib.CameraPreview;

public class MainActivity extends AppCompatActivity {

    private CameraPreview cp;
    private Button mStart;
    private Button mStop;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
        setContentView(R.layout.activity_main);
        initViews();

        cp = findViewById(R.id.cp);
        cp.setPreviewRotated(true);
        cp.setAutoStartPreview(true);
    }


    @Override
    protected void onPause() {
        super.onPause();
        cp.stopPreview();
    }

    private void initViews() {
        mStart = findViewById(R.id.start);
        mStop = findViewById(R.id.stop);
        mStart.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                cp.startPreview();
            }
        });

        mStop.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                cp.stopPreview();
            }
        });
    }
}