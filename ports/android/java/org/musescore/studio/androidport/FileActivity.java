// SPDX-License-Identifier: GPL-3.0-only
package org.musescore.studio.androidport;

import android.app.NativeActivity;
import android.content.Intent;

public final class FileActivity extends NativeActivity {
    private long nativeHandle;

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (nativeHandle != 0) {
            onFileResult(nativeHandle, requestCode, resultCode, data);
        }
    }

    private native void onFileResult(long handle, int requestCode, int resultCode, Intent data);
}
