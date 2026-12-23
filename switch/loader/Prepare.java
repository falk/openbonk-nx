package com.megabonk.launcher;

import android.content.Context;
import java.io.File;
import java.nio.file.Paths;

public final class Prepare {
    public static void main(String[] args) throws Exception {
        File cache = new File(args[1]);
        if (!cache.mkdirs()) throw new IllegalStateException("Expected a fresh cache folder");
        Context context = new Context(Paths.get(args[0]), cache);
        new LauncherDiagnosticGenerator(context, System.out::println)
            .prepare(new File(args[2]), new File(args[3]));
    }
}
