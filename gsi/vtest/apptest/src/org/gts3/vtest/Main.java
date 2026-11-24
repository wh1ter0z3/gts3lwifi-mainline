// SPDX-License-Identifier: Apache-2.0
package org.gts3.vtest;

import android.app.Activity;
import android.os.Bundle;
import java.io.*;

// Copies the clips from the APK's assets, runs dectest (packaged as
// libdectest.so so that it sits executable in the native library folder) on
// each test given in the intent's "tests" extra (";"-separated, as dectest's
// arguments), and writes the output to files/result.txt; "done" at the end.
public class Main extends Activity {
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        final String tests = getIntent().getStringExtra("tests");
        new Thread(new Runnable() { public void run() { Main.this.run(tests); } }).start();
    }

    private void run(String tests) {
        File out = new File(getFilesDir(), "result.txt");
        try (PrintWriter w = new PrintWriter(new FileWriter(out))) {
            for (String a : getAssets().list("")) {
                if (!a.contains(".")) continue;
                File f = new File(getFilesDir(), a);
                if (f.exists()) continue;
                try (InputStream in = getAssets().open(a); OutputStream o = new FileOutputStream(f)) {
                    byte[] buf = new byte[1 << 16];
                    int n;
                    while ((n = in.read(buf)) > 0) o.write(buf, 0, n);
                }
            }
            String bin = getApplicationInfo().nativeLibraryDir + "/libdectest.so";
            for (String t : (tests == null ? "" : tests).split(";")) {
                if (t.trim().isEmpty()) continue;
                String[] args = t.trim().split(" ");
                String[] cmd = new String[args.length + 1];
                cmd[0] = bin;
                cmd[1] = new File(getFilesDir(), args[0]).getPath();
                System.arraycopy(args, 1, cmd, 2, args.length - 1);
                Process p = new ProcessBuilder(cmd).redirectErrorStream(true).start();
                BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream()));
                String line, last = "(no output)";
                while ((line = r.readLine()) != null) last = line;
                w.println(t + " => " + last + " (exit " + p.waitFor() + ")");
                w.flush();
            }
            w.println("done");
        } catch (Exception e) {
            try (PrintWriter w = new PrintWriter(new FileWriter(out, true))) { w.println("error: " + e); } catch (IOException ignored) {}
        }
        finish();
    }
}
