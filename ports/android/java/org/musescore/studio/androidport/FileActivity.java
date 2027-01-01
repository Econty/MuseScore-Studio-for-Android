// SPDX-License-Identifier: GPL-3.0-only
package org.musescore.studio.androidport;

import android.animation.ValueAnimator;
import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Intent;
import android.content.res.Configuration;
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
import android.graphics.Rect;
import android.graphics.Path;
import android.graphics.Region;
import android.graphics.RegionIterator;
import android.view.DisplayCutout;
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
    private int barAnimations;
    private int[] lastBarInsets;
    // Android owns the edge arrow; we cannot change its position or shape.
    // On API 34+ the predictive-back progress lets our content temporarily
    // clear the safe edge (including a display cutout), without reserving
    // permanent navigation margins or blocking Android's back gesture.
    private Object predictiveBackCallback;
    private boolean backGestureActive;
    private int backGestureEdge=-1;
    private int backGestureSafe;
    private int backGestureIndicator;

    private void installPredictiveBack() {
        if(Build.VERSION.SDK_INT>=34)predictiveBackCallback=BackApi34.install(this);
        else if(Build.VERSION.SDK_INT>=33)predictiveBackCallback=BackApi33.install(this);
    }

    private void removePredictiveBack() {
        endBackGesture();
        if(Build.VERSION.SDK_INT>=33&&predictiveBackCallback!=null)BackApi33.remove(this,predictiveBackCallback);
        predictiveBackCallback=null;
    }

    private void beginBackGesture(int edge,float touchX,float touchY,float progress) {
        endBackGesture();
        View decor=getWindow().getDecorView();
        WindowInsets insets=decor.getRootWindowInsets();
        // Three-button/hardware back, IME dismissal and a non-edge event do
        // not create the visual side reservation.
        if((edge!=0&&edge!=1)||!Float.isFinite(touchX)||!Float.isFinite(touchY)
            ||decor.getWidth()<=0||decor.getHeight()<=0
            ||(insets!=null&&insets.isVisible(WindowInsets.Type.ime())))return;
        DisplayCutout cut=insets==null?null:insets.getDisplayCutout();
        backGestureSafe=cut==null?0:(edge==0?cut.getSafeInsetLeft():cut.getSafeInsetRight());
        // A conservative clearance estimate, not an attempt to draw or
        // relocate the OEM back indicator. Coordinates are decor pixels.
        backGestureIndicator=Math.round(44f*decor.getResources().getDisplayMetrics().density);
        backGestureEdge=edge;backGestureActive=true;
        publishBackGesture(progress);
    }

    private void publishBackGesture(float progress) {
        if(!backGestureActive||nativeHandle==0)return;
        View decor=getWindow().getDecorView();
        onBackGestureInsets(nativeHandle,decor.getWidth(),decor.getHeight(),backGestureEdge,
            backGestureSafe,backGestureIndicator,progress,true);
    }

    private void endBackGesture() {
        if(!backGestureActive)return;
        backGestureActive=false;backGestureEdge=-1;
        if(nativeHandle!=0)onBackGestureInsets(nativeHandle,0,0,-1,0,0,0f,false);
    }

    private void commitPredictiveBack() {
        endBackGesture();
        // Native key handling remains the one source of back navigation:
        // dismiss keyboard/popups, switch from the score, protect dirty work.
        if(nativeHandle==0||!onPredictiveBackInvoked(nativeHandle)) {
            if(!moveTaskToBack(true))finish();
        }
    }

    // Gate references to platform classes in nested API implementations so
    // the supported Android 11/12 build can keep its legacy key handling.
    private static final class BackApi33 {
        static Object install(FileActivity activity) {
            android.window.OnBackInvokedCallback callback=activity::commitPredictiveBack;
            activity.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,callback);
            return callback;
        }
        static void remove(FileActivity activity,Object callback) {
            activity.getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(
                (android.window.OnBackInvokedCallback)callback);
        }
    }

    private static final class BackApi34 {
        static Object install(FileActivity activity) {
            android.window.OnBackAnimationCallback callback=new android.window.OnBackAnimationCallback() {
                @Override public void onBackStarted(android.window.BackEvent event) {
                    activity.beginBackGesture(event.getSwipeEdge(),event.getTouchX(),event.getTouchY(),event.getProgress());
                }
                @Override public void onBackProgressed(android.window.BackEvent event) {
                    activity.publishBackGesture(event.getProgress());
                }
                @Override public void onBackCancelled() {activity.endBackGesture();}
                @Override public void onBackInvoked() {activity.commitPredictiveBack();}
            };
            activity.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,callback);
            return callback;
        }
    }

    private int lastBarPhase=-1;
    private int barsPreviouslyVisible;
    private final Runnable hideRevealedBars = () -> {
        WindowInsets insets=getWindow().getDecorView().getRootWindowInsets();
        if(!hasWindowFocus()||insets==null||insets.isVisible(WindowInsets.Type.ime()))return;
        WindowInsetsController controller=getWindow().getInsetsController();
        if(controller!=null)controller.hide(WindowInsets.Type.navigationBars()|WindowInsets.Type.statusBars());
    };

    private void publishSystemBarInsets(WindowInsets insets,int phase) {
        if(insets==null)return;
        View decor=getWindow().getDecorView();
        android.graphics.Insets visible=insets.getInsets(WindowInsets.Type.systemBars());
        int[] next={decor.getWidth(),decor.getHeight(),visible.left,visible.top,visible.right,visible.bottom};
        if(nativeHandle!=0&&(!java.util.Arrays.equals(next,lastBarInsets)||phase!=lastBarPhase)) {
            lastBarInsets=next;lastBarPhase=phase;
            onSystemBarInsets(nativeHandle,next[0],next[1],next[2],next[3],next[4],next[5],phase);
        }
        if(phase!=0)return;
        int shown=insets.isVisible(WindowInsets.Type.ime())?0:((insets.isVisible(WindowInsets.Type.navigationBars())?1:0)|(insets.isVisible(WindowInsets.Type.statusBars())?2:0));
        if(shown!=barsPreviouslyVisible) {
            barsPreviouslyVisible=shown;
            decor.removeCallbacks(hideRevealedBars);
            if(shown!=0&&hasWindowFocus()) {
                int timeout=5000;
                if(accessibilityManager!=null)timeout=accessibilityManager.getRecommendedTimeoutMillis(timeout,
                        AccessibilityManager.FLAG_CONTENT_CONTROLS);
                decor.postDelayed(hideRevealedBars,timeout);
            }
        }
    }
    private boolean imeWasVisible;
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
    private int[] lastCutoutGeometry;
    private final ViewTreeObserver.OnGlobalLayoutListener imeLayoutListener = () -> {
        if (imeAnimations == 0) publishImeInsets(getWindow().getDecorView().getRootWindowInsets());
        if(barAnimations==0)publishSystemBarInsets(getWindow().getDecorView().getRootWindowInsets(),0);
        int[] geometry=displayCutoutGeometry();
        if(!java.util.Arrays.equals(geometry,lastCutoutGeometry)) {
            lastCutoutGeometry=geometry;
            if(nativeHandle!=0)onDisplayCutoutChanged(nativeHandle);
        }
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
        // A keyboard owns its navigation affordances while shown. Restore
        // immersive mode only when it closes, never on every inset dispatch
        // (which would cancel the user's transient system-bar swipe).
        if (insets != null && imeAnimations == 0) {
            boolean visible = insets.isVisible(WindowInsets.Type.ime());
            boolean justClosed = imeWasVisible && !visible;
            imeWasVisible = visible;
            if (justClosed && hasWindowFocus()) applyImmersiveSystemBars();
        }
    }

    private void installImeViewportListener() {
        int mode = getWindow().getAttributes().softInputMode & ~WindowManager.LayoutParams.SOFT_INPUT_MASK_ADJUST;
        getWindow().setSoftInputMode(mode | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING);
        imeContent = findViewById(android.R.id.content);
        if (imeContent == null) return;
        imeContent.getViewTreeObserver().addOnGlobalLayoutListener(imeLayoutListener);
        imeContent.setOnApplyWindowInsetsListener((view,insets)->{
            publishSystemBarInsets(insets,barAnimations>0?2:0);
            return view.onApplyWindowInsets(insets);
        });
        imeContent.setWindowInsetsAnimationCallback(new WindowInsetsAnimation.Callback(
                WindowInsetsAnimation.Callback.DISPATCH_MODE_CONTINUE_ON_SUBTREE) {
            @Override public void onPrepare(WindowInsetsAnimation animation) {
                if ((animation.getTypeMask() & WindowInsets.Type.ime()) != 0) ++imeAnimations;
                if ((animation.getTypeMask() & WindowInsets.Type.systemBars()) != 0) ++barAnimations;
            }
            @Override public WindowInsets onProgress(WindowInsets insets, List<WindowInsetsAnimation> runningAnimations) {
                if (imeAnimations > 0) publishImeInsets(insets);
                if(barAnimations>0)publishSystemBarInsets(insets,1);
                return insets;
            }
            @Override public void onEnd(WindowInsetsAnimation animation) {
                if ((animation.getTypeMask() & WindowInsets.Type.ime()) != 0) {
                    imeAnimations = Math.max(0, imeAnimations - 1);
                    if (imeAnimations == 0) publishImeInsets(getWindow().getDecorView().getRootWindowInsets());
                }
                if((animation.getTypeMask() & WindowInsets.Type.systemBars()) != 0){
                    barAnimations=Math.max(0,barAnimations-1);
                    if(barAnimations==0)publishSystemBarInsets(getWindow().getDecorView().getRootWindowInsets(),0);
                }
            }
        });
    }

    private boolean readerPresentation = false;
    private boolean readerPreviouslyAwake = false;
    private int readerPreviousOrientation = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE;

    private void setReaderPresentation(boolean enabled) {
        runOnUiThread(() -> {
            if (readerPresentation == enabled) return;
            readerPresentation = enabled;
            if (enabled) {
                readerPreviousOrientation = getRequestedOrientation();
                readerPreviouslyAwake = (getWindow().getAttributes().flags & WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) != 0;
                getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT);
            } else {
                if (!readerPreviouslyAwake) getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                setRequestedOrientation(readerPreviousOrientation);
            }
            applyImmersiveSystemBars();
        });
    }

    // True transient bars intentionally overlay content and do not expose
    // reliable layout insets. Use normal swipe reveal so Android dispatches
    // actual WindowInsetsAnimation progress and our native workspace can
    // track the bar; a one-shot accessible timeout restores full screen.
    private void applyImmersiveSystemBars() {
        WindowInsetsController controller = getWindow().getInsetsController();
        if (controller == null) return;
        controller.setSystemBarsBehavior(Build.VERSION.SDK_INT>=31?WindowInsetsController.BEHAVIOR_DEFAULT:WindowInsetsController.BEHAVIOR_SHOW_BARS_BY_SWIPE);
        WindowInsets insets = getWindow().getDecorView().getRootWindowInsets();
        if (insets == null || !insets.isVisible(WindowInsets.Type.ime())) {
            controller.hide(WindowInsets.Type.systemBars());
        }
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) applyImmersiveSystemBars();
        else {
            endBackGesture();
            getWindow().getDecorView().removeCallbacks(hideRevealedBars);
            barsPreviouslyVisible=0;
        }
    }

    @Override protected void onResume() {
        super.onResume();
        if (hasWindowFocus()) applyImmersiveSystemBars();
    }

    @Override protected void onPause() {
        endBackGesture();
        super.onPause();
    }

    @Override public void onConfigurationChanged(Configuration config) {
        endBackGesture();
        super.onConfigurationChanged(config);
        if (hasWindowFocus()) applyImmersiveSystemBars();
    }

    // Only the classic mode lets Android reserve the physical notch strip.
    // Full-window modes use the actual geometry below; system navigation
    // remains immersive, independently of this setting.
    private void setDisplayCutoutMode(int mode) {
        WindowManager.LayoutParams attributes=getWindow().getAttributes();
        int layout=mode==2 ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_NEVER
                           : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        getWindow().setDecorFitsSystemWindows(false);
        if(attributes.layoutInDisplayCutoutMode!=layout) {
            attributes.layoutInDisplayCutoutMode=layout;
            getWindow().setAttributes(attributes);
        }
    }

    // DisplayCutout paths are in display coordinates, while the native
    // solver uses the window's coordinates. Rasterize the actual filled
    // path, then conservatively cover it with a bounded union of bands.
    // No device/model-specific notch heuristics. Old/invalid OEM APIs fall
    // back to their reported bounding rectangles, never guessing a shape.
    private static final int MAX_CUTOUT_RECTS=512;
    private static List<Rect> cutoutContour(DisplayCutout cutout, View decor) {
        List<Rect> fallback=cutout.getBoundingRects();
        if(Build.VERSION.SDK_INT<31||fallback.isEmpty())return new java.util.ArrayList<>(fallback);
        try {
            Path original=cutout.getCutoutPath();
            if(original==null||original.isEmpty())return new java.util.ArrayList<>(fallback);
            int[] origin=new int[2];decor.getLocationOnScreen(origin);
            Path local=new Path(original);local.offset(-origin[0],-origin[1]);
            Region window=new Region(0,0,decor.getWidth(),decor.getHeight());
            Region filled=new Region();
            if(!filled.setPath(local,window)||filled.isEmpty())return new java.util.ArrayList<>(fallback);
            List<Rect> result=new java.util.ArrayList<>();
            for(Rect bound:fallback) {
                Rect clip=new Rect(bound);
                if(!clip.intersect(0,0,decor.getWidth(),decor.getHeight()))continue;
                Region piece=new Region(filled);piece.op(clip,Region.Op.INTERSECT);
                Rect actual=piece.getBounds();
                // Some vendors return a path in an inconsistent orientation or
                // stale coordinate space. Require agreement with each bound.
                int tol=Math.max(3,Math.min(12,Math.min(clip.width(),clip.height())/6));
                if(piece.isEmpty()||Math.abs(actual.left-clip.left)>tol||Math.abs(actual.top-clip.top)>tol
                   ||Math.abs(actual.right-clip.right)>tol||Math.abs(actual.bottom-clip.bottom)>tol) {
                    result.add(clip);continue;
                }
                // Preserve separate holes even when the platform groups them
                // in one bound. Project each filled pixel rectangle into bands
                // and union horizontal intervals; expand 1px for raster rounding.
                int step=Math.max(2,(clip.height()+95)/96);
                List<List<Rect>> bands=new java.util.ArrayList<>();
                for(int y=clip.top;y<clip.bottom;y+=step)bands.add(new java.util.ArrayList<>());
                RegionIterator it=new RegionIterator(piece);Rect r=new Rect();
                while(it.next(r)){
                    int first=(r.top-clip.top)/step,last=(r.bottom-1-clip.top)/step;
                    for(int i=first;i<=last;++i)bands.get(i).add(new Rect(r));
                }
                for(int i=0;i<bands.size();++i){
                    List<Rect> intervals=bands.get(i);
                    intervals.sort((l,rgt)->Integer.compare(l.left,rgt.left));
                    int left=0,right=0;boolean have=false;
                    int top=clip.top+i*step,bottom=Math.min(clip.bottom,top+step);
                    for(Rect interval:intervals){
                        if(have&&interval.left>right+2){
                            result.add(new Rect(Math.max(clip.left,left-1),Math.max(clip.top,top-1),
                                                Math.min(clip.right,right+1),Math.min(clip.bottom,bottom+1)));
                            have=false;
                        }
                        if(!have){left=interval.left;right=interval.right;have=true;}
                        else right=Math.max(right,interval.right);
                    }
                    if(have)result.add(new Rect(Math.max(clip.left,left-1),Math.max(clip.top,top-1),
                                                Math.min(clip.right,right+1),Math.min(clip.bottom,bottom+1)));
                }
                // Bounded complexity for very detailed paths; no clipping away
                // pieces of a hardware obstacle if its contour exceeds budget.
                if(result.size()>MAX_CUTOUT_RECTS-4)return new java.util.ArrayList<>(fallback);
            }
            return result.isEmpty()?new java.util.ArrayList<>(fallback):result;
        } catch(RuntimeException malformedVendorPath) {
            return new java.util.ArrayList<>(fallback);
        }
    }

    private int[] displayCutoutGeometry() {
        View decor=getWindow().getDecorView();
        WindowInsets insets=decor.getRootWindowInsets();
        if(insets==null||decor.getWidth()<=0||decor.getHeight()<=0)return null;
        DisplayCutout cutout=insets.getDisplayCutout();
        List<Rect> bounds=new java.util.ArrayList<>();
        if(cutout!=null) {
            bounds.addAll(cutoutContour(cutout,decor));
            android.graphics.Insets waterfall=cutout.getWaterfallInsets();
            int w=decor.getWidth(),h=decor.getHeight();
            if(waterfall.left>0)bounds.add(new Rect(0,0,waterfall.left,h));
            if(waterfall.top>0)bounds.add(new Rect(0,0,w,waterfall.top));
            if(waterfall.right>0)bounds.add(new Rect(w-waterfall.right,0,w,h));
            if(waterfall.bottom>0)bounds.add(new Rect(0,h-waterfall.bottom,w,h));
        }
        int[] result=new int[6+bounds.size()*4];
        result[0]=decor.getWidth();result[1]=decor.getHeight();
        if(cutout!=null) {
            result[2]=cutout.getSafeInsetLeft(); result[3]=cutout.getSafeInsetTop();
            result[4]=cutout.getSafeInsetRight();result[5]=cutout.getSafeInsetBottom();
        }
        for(int i=0;i<bounds.size();++i) {
            Rect b=bounds.get(i);int offset=6+i*4;
            result[offset]=b.left;result[offset+1]=b.top;
            result[offset+2]=b.right;result[offset+3]=b.bottom;
        }
        return result;
    }

    private boolean systemSplashExited = Build.VERSION.SDK_INT < 31;
    private long launchFocusSince = -1;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        // Fit only visible system insets; hidden bars reserve no content area.
        // Adaptive full-window layout is the default; native preferences restore a saved choice.
        getWindow().setDecorFitsSystemWindows(false);
        setDisplayCutoutMode(nativeHandle!=0?initialCutoutMode(nativeHandle):0);
        applyImmersiveSystemBars();
        installImeViewportListener();
        installPredictiveBack();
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
        removePredictiveBack();
        getWindow().getDecorView().removeCallbacks(hideRevealedBars);
        if (imeContent != null) {
            imeContent.setOnApplyWindowInsetsListener(null);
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

    // File-manager grants are tied to the receiving Activity; keep the
    // original Intent and URI, not a guessed filesystem path.
    private static android.net.Uri scoreViewUri(Intent intent) {
        if (intent == null || !Intent.ACTION_VIEW.equals(intent.getAction())) return null;
        android.net.Uri uri = intent.getData();
        if (uri == null) return null;
        String scheme = uri.getScheme();
        return "content".equals(scheme) || "file".equals(scheme) ? uri : null;
    }

    private android.net.Uri launchScoreUri() {
        return scoreViewUri(getIntent());
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (scoreViewUri(intent) == null) return;
        setIntent(intent);
        if (nativeHandle != 0) onExternalScore(nativeHandle, intent);
    }

    private native void onExternalScore(long handle, Intent intent);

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
        if (clipboard == null || !ClipDescription.MIMETYPE_TEXT_PLAIN.equals(mime)
                || bytes.length == 0 || bytes.length > MAX_CLIPBOARD_BYTES) {
            return false;
        }
        String text = new String(bytes, StandardCharsets.UTF_8);
        // Only real text may leave the application's notation clipboard.
        clipboard.setPrimaryClip(ClipData.newPlainText("MuseScore text", text));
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
        case 5: type = PointerIcon.TYPE_COPY; break;
        case 6: type = PointerIcon.TYPE_NO_DROP; break;
        case 7: type = PointerIcon.TYPE_ALL_SCROLL; break;
        default: type = PointerIcon.TYPE_ARROW; break;
        }
        runOnUiThread(() -> getWindow().getDecorView().setPointerIcon(PointerIcon.getSystemIcon(this, type)));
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
    // Exact immutable PDF page snapshot produced by the native engraver.
    // The OS print UI is the only path to a real printer; onWrite asks native
    // code for only the requested pages, retaining vector artwork.
    private native boolean writePreparedPrint(long token, int[] selectedPages, int fd);
    private native void closePreparedPrint(long token);
    public boolean printServiceAvailable() { return getPackageManager().hasSystemFeature(android.content.pm.PackageManager.FEATURE_PRINTING) && getSystemService(PRINT_SERVICE) != null; }
    public boolean showPrintDialog(long token, int pageCount, String title) {
        final android.print.PrintManager manager = (android.print.PrintManager)getSystemService(PRINT_SERVICE);
        if (manager == null || pageCount <= 0) return false;
        final String name = title == null || title.isEmpty() ? "MuseScore Studio" : title;
        runOnUiThread(() -> {
            try {
                manager.print(name, new android.print.PrintDocumentAdapter() {
                    @Override public void onLayout(android.print.PrintAttributes oldAttributes,
                            android.print.PrintAttributes newAttributes, android.os.CancellationSignal cancel,
                            LayoutResultCallback callback, Bundle extras) {
                        if (cancel.isCanceled()) { callback.onLayoutCancelled(); return; }
                        android.print.PrintDocumentInfo info = new android.print.PrintDocumentInfo.Builder(name + ".pdf")
                                .setContentType(android.print.PrintDocumentInfo.CONTENT_TYPE_DOCUMENT)
                                .setPageCount(pageCount).build();
                        callback.onLayoutFinished(info, !newAttributes.equals(oldAttributes));
                    }
                    @Override public void onWrite(android.print.PageRange[] ranges, android.os.ParcelFileDescriptor output,
                            android.os.CancellationSignal cancel, WriteResultCallback callback) {
                        new Thread(() -> {
                            boolean written=false;
                            try (android.os.ParcelFileDescriptor fd=output) {
                                java.util.TreeSet<Integer> selected=new java.util.TreeSet<>();
                                for(android.print.PageRange range:ranges) {
                                    int last=Math.min(pageCount-1,range.getEnd());
                                    for(int index=Math.max(0,range.getStart());index<=last&&!cancel.isCanceled();index++)selected.add(index);
                                }
                                if (!cancel.isCanceled()&&!selected.isEmpty()) {
                                    int[] pages=new int[selected.size()];int n=0;
                                    for(int page:selected)pages[n++]=page;
                                    written=writePreparedPrint(token,pages,fd.getFd());
                                }
                            } catch (Exception ignored) {}
                            final boolean success=written;
                            runOnUiThread(() -> {
                                if(cancel.isCanceled())callback.onWriteCancelled();
                                else if(success)callback.onWriteFinished(ranges);
                                else callback.onWriteFailed(null);
                            });
                        },"MuseScorePrint").start();
                    }
                    @Override public void onFinish() { closePreparedPrint(token); }
                },new android.print.PrintAttributes.Builder().build());
            } catch (RuntimeException error) { closePreparedPrint(token); }
        });
        return true;
    }

    private native void onFileResult(long handle, int requestCode, int resultCode, Intent data);
    private native void onTextInput(long handle, long session, String text, int start, int end, boolean done);
    private native void onImeOcclusion(long handle, int pixels);
    private native int initialCutoutMode(long handle);
    private native void onDisplayCutoutChanged(long handle);
    private native void onSystemBarInsets(long handle,int width,int height,int left,int top,int right,int bottom,int phase);
    private native void onBackGestureInsets(long handle,int width,int height,int edge,int safe,int indicator,float progress,boolean active);
    private native boolean onPredictiveBackInvoked(long handle);
}
