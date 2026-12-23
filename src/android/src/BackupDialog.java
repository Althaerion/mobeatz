package org.cagnulen.qdomyoszwift;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;

import java.io.File;
import java.io.FileDescriptor;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * The system dialogs of the Datensicherung (backup.cpp): where the file goes and which one to restore. Only the chosen
 * file is touched, in between it is a copy in the cache of the app.
 */
public class BackupDialog {
    private static final String TAG = "BackupDialog";
    private static volatile boolean canceled = false;

    /** The app closes: a copy that is under way fails. */
    public static void setCanceled(boolean canceled) {
        BackupDialog.canceled = canceled;
    }

    public static Intent target(String name) {
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("application/octet-stream"); // the name keeps its ending
        intent.putExtra(Intent.EXTRA_TITLE, name);
        return intent;
    }

    public static Intent source() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*"); // some apps know no type for it
        return intent;
    }

    /** Copies the file to the chosen place. True only when all of it was taken and closed without an error. */
    public static boolean write(Context context, Intent data, String file) {
        ContentResolver resolver = context.getContentResolver();
        Uri uri = data.getData();
        if (uri == null) {
            return false;
        }
        try (InputStream in = new FileInputStream(file);
             ParcelFileDescriptor target = open(resolver, uri)) {
            if (target == null) {
                throw new IOException("no file");
            }
            try (FileOutputStream out = new FileOutputStream(target.getFileDescriptor())) {
                copy(in, out);
                out.flush();
                try {
                    target.getFileDescriptor().sync();
                } catch (IOException e) {
                    if (!isPipe(target.getFileDescriptor())) {
                        throw e; // it may not be on the disk
                    }
                    Log.i(TAG, "a pipe, not a file"); // the app at its other end reports errors when closing
                }
                if (target.canDetectErrors()) {
                    target.checkError();
                }
            }
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "writing failed", e);
            try {
                DocumentsContract.deleteDocument(resolver, uri); // half a file is of no use
            } catch (Throwable ignored) {
                Log.w(TAG, "the rest stays there");
            }
            return false;
        }
    }

    /** Removes the file that the dialog has created, when nothing comes into it. One with a content stays. */
    public static void discard(Context context, Intent data) {
        ContentResolver resolver = context.getContentResolver();
        Uri uri = data.getData();
        try {
            boolean empty;
            try (InputStream in = resolver.openInputStream(uri)) {
                empty = in != null && in.read() < 0;
            }
            if (empty) {
                DocumentsContract.deleteDocument(resolver, uri);
            }
        } catch (Throwable e) {
            Log.w(TAG, "the empty file stays there", e);
        }
    }

    /** Copies the chosen file. False if it cannot be read completely. */
    public static boolean read(Context context, Intent data, String file) {
        Uri uri = data.getData();
        if (uri == null) {
            return false;
        }
        try (InputStream in = context.getContentResolver().openInputStream(uri);
             OutputStream out = new FileOutputStream(file)) {
            if (in == null) {
                return false;
            }
            copy(in, out);
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "reading failed", e);
            new File(file).delete();
            return false;
        }
    }

    // "wt" cuts off the rest of a longer file that is replaced. Not every app knows it
    private static ParcelFileDescriptor open(ContentResolver resolver, Uri uri) throws FileNotFoundException {
        try {
            return resolver.openFileDescriptor(uri, "wt");
        } catch (IllegalArgumentException | UnsupportedOperationException | FileNotFoundException e) {
            return resolver.openFileDescriptor(uri, "w");
        }
    }

    private static boolean isPipe(FileDescriptor file) throws ErrnoException {
        int mode = Os.fstat(file).st_mode;
        return OsConstants.S_ISFIFO(mode) || OsConstants.S_ISSOCK(mode);
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[65536];
        for (int read = in.read(buffer); read >= 0; read = in.read(buffer)) {
            if (canceled) {
                throw new IOException("canceled");
            }
            out.write(buffer, 0, read);
        }
    }
}
