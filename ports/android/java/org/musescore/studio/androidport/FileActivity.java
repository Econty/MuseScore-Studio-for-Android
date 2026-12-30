// SPDX-License-Identifier: GPL-3.0-only
package org.musescore.studio.androidport;

import android.animation.ValueAnimator;
import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import java.nio.charset.StandardCharsets;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.URL;
import javax.net.ssl.HttpsURLConnection;
import org.json.JSONArray;
import org.json.JSONObject;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.KeyEvent;
import android.view.PointerIcon;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowInsetsAnimation;
import android.view.ViewTreeObserver;
import java.util.List;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.accessibility.AccessibilityManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.TextView;
import android.window.SplashScreen;
import android.window.SplashScreenView;

public final class FileActivity extends NativeActivity {
    private long nativeHandle;
    private android.media.AudioManager audio;
    private android.media.AudioFocusRequest focus;
    private boolean focused;
    private final android.content.BroadcastReceiver noisy = new android.content.BroadcastReceiver() {
        @Override public void onReceive(android.content.Context context, Intent intent) {
            if (nativeHandle != 0 && android.media.AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction())) {
                onAudioChange(nativeHandle, 0);
            }
        }
    };
    private boolean mediaFocus(boolean active) {
        if (audio == null || focus == null) return false;
        if (!active) {
            if (focused) audio.abandonAudioFocusRequest(focus);
            focused = false;
        } else if (!focused) {
            focused = audio.requestAudioFocus(focus) == android.media.AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
        }
        return !active || focused;
    }

    private String[] audioOutputs() {
        java.util.ArrayList<String> results = new java.util.ArrayList<>();
        if (audio != null) {
            for (android.media.AudioDeviceInfo device : audio.getDevices(android.media.AudioManager.GET_DEVICES_OUTPUTS)) {
                if (device.getType() != android.media.AudioDeviceInfo.TYPE_TELEPHONY
                        && device.getType() != android.media.AudioDeviceInfo.TYPE_BUILTIN_EARPIECE) {
                    results.add(device.getId() + " " + device.getProductName() + " (" + device.getId() + ")");
                }
            }
        }
        return results.toArray(new String[0]);
    }

    private native void onAudioChange(long handle, int change);
    private AndroidMidiInput midiInput;
    private ScoreAccessibilityView accessibilityView;
    private AccessibilityManager accessibilityManager;
    private final AccessibilityManager.AccessibilityStateChangeListener accessibilityListener =
            new AccessibilityManager.AccessibilityStateChangeListener() {
        @Override public void onAccessibilityStateChanged(boolean enabled) {
            if (nativeHandle != 0) {
                onAccessibilityChanged(nativeHandle, enabled);
            }
        }
    };
    private ScoreEditText textInput;
    // IME panning belongs to the native renderer; never let the framework
    // also resize or pan the NativeActivity surface.
    private View imeContent;
    private int imeOcclusion = 0;
    private int imeAnimations;
    private boolean imeMonitorScheduled;
    private final Runnable imeMonitor = new Runnable() {
        @Override public void run() {
            imeMonitorScheduled = false;
            if (imeAnimations == 0) publishImeInsets(getWindow().getDecorView().getRootWindowInsets());
            if (textInput != null || imeOcclusion > 0) scheduleImeMonitor();
        }
    };
    private void scheduleImeMonitor() {
        if (!imeMonitorScheduled && imeContent != null) {
            imeMonitorScheduled = true;
            imeContent.postDelayed(imeMonitor, 100);
        }
    }
    private int unoccludedDecorBottom, unoccludedDecorWidth;
    private final ViewTreeObserver.OnGlobalLayoutListener imeLayoutListener = () -> {
        if (imeAnimations == 0) publishImeInsets(getWindow().getDecorView().getRootWindowInsets());
    };

    private int overlappingImeHeight(WindowInsets insets) {
        if (insets == null) return 0;
        int inset = insets.getInsets(WindowInsets.Type.ime()).bottom;
        final View decor = getWindow().getDecorView();
        final View content = imeContent;
        if (content == null || decor.getHeight() <= 0 || content.getHeight() <= 0) return Math.max(0, inset);
        int[] decorPosition = new int[2], contentPosition = new int[2];
        decor.getLocationOnScreen(decorPosition);
        content.getLocationOnScreen(contentPosition);
        int decorBottom = decorPosition[1] + decor.getHeight();
        if (inset <= 0) {
            if (imeAnimations == 0) {
                unoccludedDecorBottom = decorBottom;
                unoccludedDecorWidth = decor.getWidth();
            }
            return 0;
        }
        // Some OEMs resize the decor despite adjustNothing. The unoccluded
        // bottom for the same orientation avoids counting the resize twice.
        int fullBottom = unoccludedDecorWidth == decor.getWidth()
                ? Math.max(decorBottom, unoccludedDecorBottom) : decorBottom;
        int keyboardTop = fullBottom - inset;
        int contentBottom = contentPosition[1] + content.getHeight();
        // Navigation/system bars already outside the native content are not
        // counted twice. A floating hardware/soft keyboard with no bottom
        // inset leaves the application untouched.
        return Math.max(0, Math.min(content.getHeight(), contentBottom - keyboardTop));
    }

    private void publishImeInsets(WindowInsets insets) {
        int value = overlappingImeHeight(insets);
        if (value != imeOcclusion) {
            imeOcclusion = value;
            if (nativeHandle != 0) onImeOcclusion(nativeHandle, value);
        }
    }

    private void installImeViewportListener() {
        int mode = getWindow().getAttributes().softInputMode & ~WindowManager.LayoutParams.SOFT_INPUT_MASK_ADJUST;
        getWindow().setSoftInputMode(mode | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING);
        imeContent = findViewById(android.R.id.content);
        if (imeContent == null) return;
        imeContent.getViewTreeObserver().addOnGlobalLayoutListener(imeLayoutListener);
        imeContent.setWindowInsetsAnimationCallback(new WindowInsetsAnimation.Callback(
                WindowInsetsAnimation.Callback.DISPATCH_MODE_CONTINUE_ON_SUBTREE) {
            @Override public void onPrepare(WindowInsetsAnimation animation) {
                if ((animation.getTypeMask() & WindowInsets.Type.ime()) != 0) ++imeAnimations;
            }
            @Override public WindowInsets onProgress(WindowInsets insets, List<WindowInsetsAnimation> runningAnimations) {
                if (imeAnimations > 0) publishImeInsets(insets);
                return insets;
            }
            @Override public void onEnd(WindowInsetsAnimation animation) {
                if ((animation.getTypeMask() & WindowInsets.Type.ime()) != 0) {
                    imeAnimations = Math.max(0, imeAnimations - 1);
                    if (imeAnimations == 0) publishImeInsets(getWindow().getDecorView().getRootWindowInsets());
                }
            }
        });
    }

    private boolean readerPresentation = false;
    private boolean readerPreviouslyAwake = false;
    private boolean readerStatusVisible = true, readerNavigationVisible = true;
    private int readerPreviousBarsBehavior = WindowInsetsController.BEHAVIOR_DEFAULT;
    private int readerPreviousOrientation = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE;

    private void setReaderPresentation(boolean enabled) {
        runOnUiThread(() -> {
            if (readerPresentation == enabled) return;
            readerPresentation = enabled;
            if (enabled) {
                readerPreviousOrientation = getRequestedOrientation();
                readerPreviouslyAwake = (getWindow().getAttributes().flags & WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) != 0;
                getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                WindowInsets insets = getWindow().getDecorView().getRootWindowInsets();
                WindowInsetsController controller = getWindow().getInsetsController();
                if (insets != null) {
                    readerStatusVisible = insets.isVisible(WindowInsets.Type.statusBars());
                    readerNavigationVisible = insets.isVisible(WindowInsets.Type.navigationBars());
                }
                if (controller != null) {
                    readerPreviousBarsBehavior = controller.getSystemBarsBehavior();
                    controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                    controller.hide(WindowInsets.Type.systemBars());
                }
                setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT);
            } else {
                if (!readerPreviouslyAwake) getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                WindowInsetsController controller = getWindow().getInsetsController();
                if (controller != null) {
                    controller.setSystemBarsBehavior(readerPreviousBarsBehavior);
                    if (readerStatusVisible) controller.show(WindowInsets.Type.statusBars());
                    else controller.hide(WindowInsets.Type.statusBars());
                    if (readerNavigationVisible) controller.show(WindowInsets.Type.navigationBars());
                    else controller.hide(WindowInsets.Type.navigationBars());
                }
                setRequestedOrientation(readerPreviousOrientation);
            }
        });
    }

    private boolean systemSplashExited = Build.VERSION.SDK_INT < 31;
    private long launchFocusSince = -1;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        installImeViewportListener();
        audio = getSystemService(android.media.AudioManager.class);
        focus = new android.media.AudioFocusRequest.Builder(android.media.AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(new android.media.AudioAttributes.Builder()
                    .setUsage(android.media.AudioAttributes.USAGE_MEDIA)
                    .setContentType(android.media.AudioAttributes.CONTENT_TYPE_MUSIC).build())
                .setWillPauseWhenDucked(true)
                .setOnAudioFocusChangeListener(new android.media.AudioManager.OnAudioFocusChangeListener() {
                    @Override public void onAudioFocusChange(int change) {
                        if (change == android.media.AudioManager.AUDIOFOCUS_LOSS) focused = false;
                        if (nativeHandle != 0) onAudioChange(nativeHandle, change);
                    }
                }).build();
        registerReceiver(noisy, new android.content.IntentFilter(android.media.AudioManager.ACTION_AUDIO_BECOMING_NOISY));
        accessibilityManager = getSystemService(AccessibilityManager.class);
        if (accessibilityManager != null) {
            accessibilityView = new ScoreAccessibilityView(this);
            addContentView(accessibilityView, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            accessibilityManager.addAccessibilityStateChangeListener(accessibilityListener);
            accessibilityListener.onAccessibilityStateChanged(accessibilityManager.isEnabled());
        }
        if (Build.VERSION.SDK_INT >= 31) {
            getSplashScreen().setOnExitAnimationListener(new SplashScreen.OnExitAnimationListener() {
                @Override
                public void onSplashScreenExit(SplashScreenView splash) {
                    splash.remove();
                    systemSplashExited = true;
                }
            });
        }
    }

    private boolean launchArtworkVisible() {
        if (!hasWindowFocus()) {
            launchFocusSince = -1;
            return false;
        }
        if (launchFocusSince < 0) {
            launchFocusSince = SystemClock.uptimeMillis();
        }
        // Android does not deliver an exit callback for every activity launch.
        return systemSplashExited || SystemClock.uptimeMillis() - launchFocusSince >= 550;
    }

    private void connectMidi(int mode) {
        if (midiInput == null) {
            midiInput = new AndroidMidiInput(this);
        }
        midiInput.connect(mode);
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(requestCode, permissions, results);
        if (midiInput != null && requestCode == AndroidMidiInput.REQUEST_MIDI_BLUETOOTH) {
            midiInput.bluetoothPermissionResult();
        }
    }

    @Override
    protected void onDestroy() {
        if (imeContent != null) {
            if (imeContent.getViewTreeObserver().isAlive()) imeContent.getViewTreeObserver().removeOnGlobalLayoutListener(imeLayoutListener);
            imeContent.setWindowInsetsAnimationCallback(null);
            imeContent.removeCallbacks(imeMonitor);
            imeMonitorScheduled = false;
            imeContent = null;
        }
        if (accessibilityManager != null) {
            accessibilityManager.removeAccessibilityStateChangeListener(accessibilityListener);
        }
        if (midiInput != null) {
            midiInput.stop();
        }
        unregisterReceiver(noisy);
        mediaFocus(false);
        super.onDestroy();
    }

    void deliverMidiBytes(byte[] bytes) {
        if (nativeHandle != 0) {
            onMidiBytes(nativeHandle, bytes);
        }
    }

    void deliverMidiStatus(String status) {
        if (nativeHandle != 0) {
            onMidiStatus(nativeHandle, status);
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (nativeHandle != 0) {
            onFileResult(nativeHandle, requestCode, resultCode, data);
        }
    }

    private final class ScoreEditText extends EditText {
        private final long session;
        private boolean waiting;
        private boolean replacing;

        ScoreEditText(long session) {
            super(FileActivity.this);
            this.session = session;
        }

        private void send(boolean done) {
            if (textInput == this && nativeHandle != 0 && !replacing) {
                onTextInput(nativeHandle, session, getText().toString(),
                            getSelectionStart(), getSelectionEnd(), done);
            }
        }

        private void queueUpdate() {
            if (textInput != this || replacing || waiting) {
                return;
            }
            waiting = true;
            post(new Runnable() {
                @Override public void run() {
                    waiting = false;
                    send(false);
                }
            });
        }

        @Override
        protected void onSelectionChanged(int start, int end) {
            super.onSelectionChanged(start, end);
            queueUpdate();
        }
    }

    private boolean beginTextInput(long session, String initial, int maximumLength, boolean multiline) {
        if (textInput != null) {
            showTextKeyboard();
            return true;
        }
        ScoreEditText editor = new ScoreEditText(session);
        editor.setSingleLine(!multiline);
        editor.setInputType(InputType.TYPE_CLASS_TEXT
                            | (multiline ? InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES
                                         : InputType.TYPE_TEXT_FLAG_CAP_SENTENCES));
        editor.setImeOptions((multiline ? EditorInfo.IME_FLAG_NO_ENTER_ACTION : EditorInfo.IME_ACTION_DONE)
                             | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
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
                editor.queueUpdate();
            }
        });
        // The OpenGL textbox uses the real IME inset rather than assuming a keyboard height.
        editor.setOnApplyWindowInsetsListener((view, insets) -> {
            if (imeAnimations == 0) publishImeInsets(getWindow().getDecorView().getRootWindowInsets());
            return insets;
        });
        editor.setOnEditorActionListener(new TextView.OnEditorActionListener() {
            @Override public boolean onEditorAction(TextView view, int action, KeyEvent event) {
                if (multiline) {
                    return false;
                }
                if (event != null && (event.getKeyCode() == KeyEvent.KEYCODE_ENTER || event.getKeyCode() == KeyEvent.KEYCODE_NUMPAD_ENTER)) {
                    if (event.getAction() != KeyEvent.ACTION_UP) {
                        return true;
                    }
                } else if (action != EditorInfo.IME_ACTION_DONE) {
                    return false;
                }
                editor.send(true);
                return true;
            }
        });
        textInput = editor;
        addContentView(editor, new FrameLayout.LayoutParams(1, 1));
        if (!editor.requestFocus()) {
            endTextInput();
            return false;
        }
        showTextKeyboard();
        return true;
    }

    private int textInputOccludedHeight() {
        // The animation callback supplies intermediate insets. A final root
        // inset (e.g. on older OEM implementations) is the fallback.
        return imeAnimations > 0 ? imeOcclusion : overlappingImeHeight(getWindow().getDecorView().getRootWindowInsets());
    }

    private void replaceTextInput(String value) {
        ScoreEditText editor = textInput;
        if (editor != null) {
            editor.replacing = true;
            editor.setText(value);
            editor.setSelection(editor.length());
            editor.replacing = false;
            android.view.inputmethod.InputMethodManager manager = getSystemService(android.view.inputmethod.InputMethodManager.class);
            if (manager != null) {
                manager.restartInput(editor);
            }
        }
    }

    private void setTextSelection(int start, int end) {
        if (textInput != null && start >= 0 && end >= 0 && start <= textInput.length() && end <= textInput.length()
                && (start != textInput.getSelectionStart() || end != textInput.getSelectionEnd())) {
            textInput.setSelection(start, end);
        }
    }

    private void showTextKeyboard() {
        scheduleImeMonitor(); // Fallback for OEMs which skip the inset animation callback.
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

    private void hideTextKeyboard() {
        EditText editor = textInput;
        if (editor != null) {
            WindowInsetsController controller = editor.getWindowInsetsController();
            if (controller != null) controller.hide(WindowInsets.Type.ime());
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
        if (imeContent != null) imeContent.requestApplyInsets();
        scheduleImeMonitor();
    }

    // Keep Binder transactions comfortably below Android's shared 1 MiB buffer.
    private static final int MAX_CLIPBOARD_BYTES = 320 * 1024;
    private static final String[] SCORE_CLIP_TYPES = {
        "application/musescore/stafflist", "application/musescore/symbollist", "application/musescore/symbol"
    };

    private boolean writeClipboard(String mime, byte[] bytes) {
        ClipboardManager clipboard = getSystemService(ClipboardManager.class);
        if (clipboard == null || bytes.length == 0 || bytes.length > MAX_CLIPBOARD_BYTES) {
            return false;
        }
        String text = new String(bytes, StandardCharsets.UTF_8);
        if (mime.equals(ClipDescription.MIMETYPE_TEXT_PLAIN)) {
            clipboard.setPrimaryClip(ClipData.newPlainText("MuseScore text", text));
        } else {
            clipboard.setPrimaryClip(new ClipData("MuseScore selection", new String[] { mime }, new ClipData.Item(text)));
        }
        return true;
    }

    private int scoreClipType() {
        ClipboardManager clipboard = getSystemService(ClipboardManager.class);
        ClipDescription description = clipboard == null ? null : clipboard.getPrimaryClipDescription();
        if (description != null) {
            for (int i = 0; i < SCORE_CLIP_TYPES.length; ++i) {
                if (description.hasMimeType(SCORE_CLIP_TYPES[i])) {
                    return i + 1;
                }
            }
        }
        return 0;
    }

    private byte[] readScoreClipboard(String expectedMime) {
        ClipboardManager clipboard = getSystemService(ClipboardManager.class);
        ClipData data = clipboard == null ? null : clipboard.getPrimaryClip();
        if (data == null || data.getItemCount() != 1 || !data.getDescription().hasMimeType(expectedMime)) {
            return null;
        }
        CharSequence text = data.getItemAt(0).getText();
        if (text == null || text.length() > MAX_CLIPBOARD_BYTES) {
            return null;
        }
        byte[] bytes = text.toString().getBytes(StandardCharsets.UTF_8);
        return bytes.length <= MAX_CLIPBOARD_BYTES ? bytes : null;
    }

    private void setResizePointer(int direction) {
        int type;
        switch (direction) {
        case 1: type = PointerIcon.TYPE_HORIZONTAL_DOUBLE_ARROW; break;
        case 2: type = PointerIcon.TYPE_VERTICAL_DOUBLE_ARROW; break;
        case 3: type = PointerIcon.TYPE_TOP_LEFT_DIAGONAL_DOUBLE_ARROW; break;
        case 4: type = PointerIcon.TYPE_TOP_RIGHT_DIAGONAL_DOUBLE_ARROW; break;
        default: type = PointerIcon.TYPE_ARROW; break;
        }
        getWindow().getDecorView().setPointerIcon(PointerIcon.getSystemIcon(this, type));
    }

    private boolean reduceWindowMotion() {
        return !ValueAnimator.areAnimatorsEnabled();
    }

    private static final String RELEASES_API =
            "https://api.github.com/repos/Econty/MuseScore-Studio-for-Android/releases?per_page=20";

    private void checkPortUpdate(final long request) {
        new Thread(new Runnable() {
            @Override public void run() {
                String candidate = "";
                HttpsURLConnection connection = null;
                try {
                    connection = (HttpsURLConnection) new URL(RELEASES_API).openConnection();
                    connection.setInstanceFollowRedirects(false);
                    connection.setConnectTimeout(7000);
                    connection.setReadTimeout(7000);
                    connection.setRequestProperty("Accept", "application/vnd.github+json");
                    connection.setRequestProperty("User-Agent", "MuseScore-Studio-Android");
                    if (connection.getResponseCode() == 200) {
                        try (InputStream stream = connection.getInputStream()) {
                            ByteArrayOutputStream body = new ByteArrayOutputStream();
                            byte[] buffer = new byte[8192];
                            for (int count; (count = stream.read(buffer)) > 0; ) {
                                if (body.size() + count > 512 * 1024) {
                                    returnResult(request, "");
                                    return;
                                }
                                body.write(buffer, 0, count);
                            }
                            JSONArray releases = new JSONArray(body.toString("UTF-8"));
                            for (int i = 0; i < releases.length(); ++i) {
                                JSONObject release = releases.getJSONObject(i);
                                String tag = release.optString("tag_name");
                                if (!release.optBoolean("draft") && tag.matches("v[0-9]{4}\\.(0[1-9]|1[0-2])\\.[0-9]{2}")
                                        && tag.compareTo(candidate) > 0) {
                                    candidate = tag;
                                }
                            }
                        }
                    }
                } catch (Exception ignored) {
                    candidate = "";
                } finally {
                    if (connection != null) {
                        connection.disconnect();
                    }
                }
                returnResult(request, candidate);
            }
        }, "MuseScore update check").start();
    }

    private void returnResult(final long request, final String tag) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                if (nativeHandle != 0) {
                    onUpdateResult(nativeHandle, request, tag);
                }
            }
        });
    }

    private native void onUpdateResult(long handle, long request, String tag);

    private void updateAccessibleControls(int[] controls, String[] names) {
        if (accessibilityView != null) {
            accessibilityView.update(controls, names);
        }
    }

    boolean activateAccessibleControl(int id) {
        return nativeHandle != 0 && onAccessibleAction(nativeHandle, id, true);
    }

    void focusAccessibleControl(int id) {
        if (nativeHandle != 0) {
            onAccessibleAction(nativeHandle, id, false);
        }
    }

    private native void onAccessibilityChanged(long handle, boolean enabled);
    private native boolean onAccessibleAction(long handle, int id, boolean activate);
    private native void onMidiBytes(long handle, byte[] bytes);
    private native void onMidiStatus(long handle, String status);
    private native void onFileResult(long handle, int requestCode, int resultCode, Intent data);
    private native void onTextInput(long handle, long session, String text, int start, int end, boolean done);
    private native void onImeOcclusion(long handle, int pixels);
}
