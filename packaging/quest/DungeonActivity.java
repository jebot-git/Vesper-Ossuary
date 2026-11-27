package org.de_xr.vesperossuary;

import android.util.Log;
import java.io.File;
import java.io.IOException;
import org.libsdl.app.SDLActivity;

public final class DungeonActivity extends SDLActivity {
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
            String shading = getIntent().getStringExtra("shading");
            if (!"wrap".equals(shading) && !"sheen".equals(shading)) shading = "gouraud";
            return new String[]{"--dungeon", "--shading", shading, "--root", new File(getFilesDir(), "game").getAbsolutePath()};
        } catch (IOException error) {
            Log.e("VesperOssuary", "Could not extract game assets", error);
            return new String[]{"--help"};
        }
    }
}
