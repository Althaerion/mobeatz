package org.cagnulen.qdomyoszwift;

import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;

/**
 * The system dialog for the import of old trainings. The chosen FIT files are copied into a folder of the app, the
 * originals are only read: no write access is asked for.
 */
public class TrainingPicker {
    private static final String TAG = "TrainingPicker";

    /** folder: a whole folder, else one or more files. Both dialogs open in Documents, next to the folder of QZ. */
    public static Intent intent(boolean folder) {
        Intent intent;
        if (folder) {
            intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        } else {
            intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*"); // no reliable type for FIT
            intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            intent.putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                    DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Documents"));
        }
        return intent;
    }

    /**
     * Copies the FIT files of the result into destination and returns their paths, one per line. Of a folder those in it
     * and in its subfolder "fit". A file that cannot be read keeps its line, the import then names it.
     */
    public static String copy(Context context, Intent data, String destination) {
        ContentResolver resolver = context.getContentResolver();
        List<Uri> files = new ArrayList<>();
        List<String> names = new ArrayList<>();
        Uri uri = data.getData();
        try {
            if (uri != null && Build.VERSION.SDK_INT >= 24 && DocumentsContract.isTreeUri(uri)) {
                list(resolver, uri, DocumentsContract.getTreeDocumentId(uri), true, files, names);
            } else {
                ClipData clip = data.getClipData();
                if (clip != null) {
                    for (int i = 0; i < clip.getItemCount(); i++) {
                        files.add(clip.getItemAt(i).getUri());
                    }
                } else if (uri != null) {
                    files.add(uri);
                }
                for (Uri file : files) {
                    names.add(nameOf(resolver, file));
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "listing failed", e);
        }

        StringBuilder paths = new StringBuilder();
        for (int i = 0; i < files.size(); i++) {
            if (!names.get(i).toLowerCase(java.util.Locale.ROOT).endsWith(".fit")) {
                continue;
            }
            // a folder of its own for each: names can repeat
            File target = new File(new File(destination, String.valueOf(i)), names.get(i).replace('/', '_'));
            target.getParentFile().mkdirs();
            try (InputStream in = resolver.openInputStream(files.get(i));
                 OutputStream out = new FileOutputStream(target)) {
                byte[] buffer = new byte[65536];
                for (int read = in.read(buffer); read >= 0; read = in.read(buffer)) {
                    out.write(buffer, 0, read);
                }
            } catch (Exception e) {
                Log.w(TAG, "copying failed", e);
                target.delete();
            }
            paths.append(target.getPath()).append('\n');
        }
        return paths.toString();
    }

    private static String nameOf(ContentResolver resolver, Uri file) {
        try (Cursor cursor = resolver.query(file, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (cursor != null && cursor.moveToFirst() && cursor.getString(0) != null) {
                return cursor.getString(0);
            }
        }
        return String.valueOf(file.getLastPathSegment());
    }

    private static void list(ContentResolver resolver, Uri tree, String folder, boolean subfolders, List<Uri> files,
                             List<String> names) {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folder);
        String[] columns = {DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE};
        try (Cursor cursor = resolver.query(children, columns, null, null, null)) {
            while (cursor != null && cursor.moveToNext()) {
                String id = cursor.getString(0);
                String name = cursor.getString(1);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(cursor.getString(2))) {
                    if (subfolders && "fit".equals(name)) {
                        list(resolver, tree, id, false, files, names);
                    }
                } else {
                    files.add(DocumentsContract.buildDocumentUriUsingTree(tree, id));
                    names.add(String.valueOf(name));
                }
            }
        }
    }
}
