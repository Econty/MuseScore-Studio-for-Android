// SPDX-License-Identifier: GPL-3.0-only
package org.musescore.studio.androidport;

import android.app.NativeActivity;
import android.content.Intent;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.TextView;

public final class FileActivity extends NativeActivity {
    private long nativeHandle;
    private EditText textInput;
    private int previousSoftInputMode;

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (nativeHandle != 0) {
            onFileResult(nativeHandle, requestCode, resultCode, data);
        }
    }

    private boolean beginTextInput(long session, String initial, int maximumLength) {
        if (textInput != null) {
            showTextKeyboard();
            return true;
        }
        EditText editor = new EditText(this);
        editor.setSingleLine(true);
        editor.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        editor.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        editor.setFilters(new InputFilter[] { new InputFilter.LengthFilter(maximumLength) });
        // OpenGL draws the field. This view supplies Android's input connection.
        editor.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        editor.setAlpha(0f);
        editor.setText(initial);
        editor.setSelection(editor.length());
        editor.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable text) {
                if (textInput == editor && nativeHandle != 0) {
                    onTextInput(nativeHandle, session, text.toString(), false);
                }
            }
        });
        editor.setOnEditorActionListener(new TextView.OnEditorActionListener() {
            @Override public boolean onEditorAction(TextView view, int action, KeyEvent event) {
                if (event != null && (event.getKeyCode() == KeyEvent.KEYCODE_ENTER || event.getKeyCode() == KeyEvent.KEYCODE_NUMPAD_ENTER)) {
                    if (event.getAction() != KeyEvent.ACTION_UP) {
                        return true;
                    }
                } else if (action != EditorInfo.IME_ACTION_DONE) {
                    return false;
                }
                if (textInput == editor && nativeHandle != 0) {
                    onTextInput(nativeHandle, session, editor.getText().toString(), true);
                }
                return true;
            }
        });
        previousSoftInputMode = getWindow().getAttributes().softInputMode;
        int mode = previousSoftInputMode & ~WindowManager.LayoutParams.SOFT_INPUT_MASK_ADJUST;
        getWindow().setSoftInputMode(mode | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING);
        textInput = editor;
        addContentView(editor, new FrameLayout.LayoutParams(1, 1));
        if (!editor.requestFocus()) {
            endTextInput();
            return false;
        }
        showTextKeyboard();
        return true;
    }

    private void showTextKeyboard() {
        EditText editor = textInput;
        if (editor != null && editor.requestFocus()) {
            editor.post(new Runnable() {
                @Override public void run() {
                    WindowInsetsController controller = editor.getWindowInsetsController();
                    if (textInput == editor && editor.hasFocus() && controller != null) {
                        controller.show(WindowInsets.Type.ime());
                    }
                }
            });
        }
    }

    private void endTextInput() {
        EditText editor = textInput;
        if (editor == null) {
            return;
        }
        textInput = null;
        WindowInsetsController controller = editor.getWindowInsetsController();
        if (controller != null) {
            controller.hide(WindowInsets.Type.ime());
        }
        ((ViewGroup) editor.getParent()).removeView(editor);
        getWindow().setSoftInputMode(previousSoftInputMode);
    }

    private native void onFileResult(long handle, int requestCode, int resultCode, Intent data);
    private native void onTextInput(long handle, long session, String text, boolean done);
}
