package org.de_xr.vesperossuary.city;

import android.content.Intent;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import org.libsdl.app.SDLActivity;

public final class CityActivity extends SDLActivity {
    @Override protected String[] getLibraries() {
        return new String[]{"c++_shared", "SDL2", "openxr_loader", "vesper-city"};
    }

    @Override protected String getMainSharedObject() {
        return getApplicationInfo().nativeLibraryDir + "/libvesper-city.so";
    }

    @Override protected String[] getArguments() {
        // SDL invokes this on the game thread before SDL_main starts.
        try {
            CityAssets.prepare(this);
            List<String> args = new ArrayList<>();
            args.add("--root");
            args.add(new File(getFilesDir(), "game").getAbsolutePath());
            Intent intent = getIntent();
            if (intent != null) {
                String weather = intent.getStringExtra("weather");
                if (weather != null && !weather.isEmpty()) {
                    args.add("--weather");
                    args.add(weather);
                }
                String district = intent.getStringExtra("district");
                if (district != null && !district.isEmpty()) {
                    args.add("--district");
                    args.add(district);
                }
                String seed = intent.getStringExtra("seed");
                if (seed != null && !seed.isEmpty()) {
                    args.add("--seed");
                    args.add(seed);
                }
            }
            return args.toArray(new String[0]);
        } catch (IOException error) {
            Log.e("VesperCity", "Could not extract city assets", error);
            return new String[]{"--help"};
        }
    }
}
