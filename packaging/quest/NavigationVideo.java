package org.de_xr.vesperossuary;

import android.media.MediaRecorder;
import android.util.Log;
import android.view.Surface;
import java.io.File;
import java.io.IOException;

/** An optional, local left-eye recording. No microphone or projection permission. */
final class NavigationVideo {
    private MediaRecorder recorder;
    private Surface surface;

    synchronized Surface start(String filename, int width, int height) {
        stop();
        try {
            File file = new File(filename);
            File parent = file.getParentFile();
            if (parent == null || (!parent.isDirectory() && !parent.mkdirs()))
                throw new IOException("Cannot create recordings directory");
            MediaRecorder next = new MediaRecorder();
            recorder = next;
            next.setVideoSource(MediaRecorder.VideoSource.SURFACE);
            next.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
            next.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
            next.setVideoSize(width, height);
            next.setVideoFrameRate(30);
            next.setVideoEncodingBitRate(6_000_000);
            next.setOutputFile(file.getAbsolutePath());
            next.prepare();
            surface = next.getSurface();
            next.start();
            return surface;
        } catch (Exception failure) {
            Log.e("VesperOssuary", "Navigation video could not start", failure);
            release();
            return null;
        }
    }

    synchronized boolean active() { return recorder != null; }

    synchronized void stop() {
        if (recorder == null) return;
        try { recorder.stop(); }
        catch (RuntimeException failure) {
            Log.w("VesperOssuary", "Navigation video was too short or interrupted", failure);
        } finally { release(); }
    }

    private void release() {
        if (surface != null) { surface.release(); surface = null; }
        if (recorder != null) { recorder.reset(); recorder.release(); recorder = null; }
    }
}
