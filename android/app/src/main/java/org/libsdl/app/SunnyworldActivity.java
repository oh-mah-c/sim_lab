package org.libsdl.app;

import android.content.res.AssetManager;
import android.os.Bundle;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

// Sunnyworld entry activity: extracts bundled content (data/*.txt and the
// optional LLM GGUF under assets/llm/) into internal storage before SDL
// starts, and preloads libllama.so so NarrativeHost's dlopen finds it.
public class SunnyworldActivity extends SDLActivity {

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "llama", "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        extractAssets();
        super.onCreate(savedInstanceState);
    }

    private void extractAssets() {
        try {
            AssetManager am = getAssets();
            File root = getFilesDir();
            copyDir(am, "data", new File(root, "data"));
            File models = new File(root, "models");
            models.mkdirs();
            // copy every bundled GGUF (assets/llm/*.gguf) once
            copyDir(am, "llm", models);
        } catch (Exception e) {
            e.printStackTrace();
        }
    }

    private static void copyDir(AssetManager am, String assetDir, File dstDir) throws Exception {
        String[] kids = am.list(assetDir);
        if (kids == null) return;
        dstDir.mkdirs();
        for (String k : kids) {
            String path = assetDir + "/" + k;
            String[] sub = am.list(path);
            if (sub != null && sub.length > 0) copyDir(am, path, new File(dstDir, k));
            else {
                File dst = new File(dstDir, k);
                try {
                    if (dst.exists() && dst.length() == am.openFd(path).getLength()) continue;
                } catch (Exception ignored) { }
                copyAsset(am, path, dst);
            }
        }
    }

    private static void copyAsset(AssetManager am, String assetPath, File dst) throws Exception {
        try (InputStream in = am.open(assetPath);
             FileOutputStream out = new FileOutputStream(dst)) {
            byte[] buf = new byte[1 << 20];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
    }
}
