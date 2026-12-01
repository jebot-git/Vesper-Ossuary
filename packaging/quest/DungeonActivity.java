package org.de_xr.vesperossuary;

import android.util.Log;
import java.io.File;
import java.io.IOException;
import org.libsdl.app.SDLActivity;

public final class DungeonActivity extends SDLActivity {
    private static final String SCENE_PERMISSION = "com.oculus.permission.USE_SCENE";
    private static final int SCENE_REQUEST = 7184;
    private volatile boolean scenePermissionPending;
    private final NavigationVideo navigationVideo = new NavigationVideo();
    private volatile boolean navigationVideoResumed;

    // Called on the XR thread; the file name shares the navigation log stem.
    public android.view.Surface startNavigationVideo(String file, int width, int height) {
        return navigationVideo.start(file, width, height);
    }
    public boolean navigationVideoActive() { return navigationVideo.active(); }
    public boolean navigationVideoCanStart() { return navigationVideoResumed; }
    public void stopNavigationVideo() { navigationVideo.stop(); }

    @Override protected void onResume() {
        super.onResume();
        navigationVideoResumed = true;
    }
    @Override protected void onPause() {
        navigationVideoResumed = false;
        navigationVideo.stop();
        super.onPause();
    }
    @Override protected void onDestroy() {
        navigationVideo.stop();
        super.onDestroy();
    }

    // Called from the XR thread. Keep submitting frames while Android owns focus.
    public int scenePermission(boolean request) {
        if (checkSelfPermission(SCENE_PERMISSION) == android.content.pm.PackageManager.PERMISSION_GRANTED) return 1;
        if (request && !scenePermissionPending) {
            scenePermissionPending = true;
            runOnUiThread(() -> requestPermissions(new String[]{SCENE_PERMISSION}, SCENE_REQUEST));
        }
        return scenePermissionPending ? 2 : 0;
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        if (code == SCENE_REQUEST) {
            scenePermissionPending = false;
            return;
        }
        super.onRequestPermissionsResult(code, permissions, results);
    }

    @Override protected String[] getLibraries() {
        return new String[]{"c++_shared", "SDL2", "openxr_loader", "vesper-ossuary"};
    }
    @Override protected String getMainSharedObject() {
        return getApplicationInfo().nativeLibraryDir + "/libvesper-ossuary.so";
    }
    @Override protected String[] getArguments() {
        // SDL calls this on its game thread, before SDL_main starts.
        try {
            GameAssets.prepare(this);
            if (getPackageName().equals("org.de_xr.vesperossuary.navigation")) {
                File external = getExternalFilesDir(null);
                if (external == null) throw new IOException("Recording storage is unavailable");
                return new String[]{"--navigation-record", new File(external, "recordings").getAbsolutePath(),
                    "--root", new File(getFilesDir(), "game").getAbsolutePath()};
            }
            String shading = getIntent().getStringExtra("shading");
            if (!"wrap".equals(shading) && !"sheen".equals(shading)) shading = "gouraud";
            String style = getIntent().getStringExtra("nocte_mode");
            if (!"standard".equals(style) && !"fury".equals(style)
                    && !"wallrun".equals(style) && !"chain".equals(style)) style = "corridor";
            return new String[]{"--dungeon", "--rhythm-combat", "--nocte-mode", style,
                    "--shading", shading, "--root", new File(getFilesDir(), "game").getAbsolutePath()};
        } catch (IOException error) {
            Log.e("VesperOssuary", "Could not extract game assets", error);
            return new String[]{"--help"};
        }
    }
}
