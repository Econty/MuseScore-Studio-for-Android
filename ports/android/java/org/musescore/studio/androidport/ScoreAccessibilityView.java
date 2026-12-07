// SPDX-License-Identifier: GPL-3.0-only
package org.musescore.studio.androidport;

import android.graphics.Rect;
import android.os.Bundle;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewParent;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeProvider;
import java.util.Arrays;

final class ScoreAccessibilityView extends View {
    private static final int NONE = View.NO_ID;
    private static final int STRIDE = 6;
    private final FileActivity owner;
    private final AccessibilityManager manager;
    private int[] controls = new int[0];
    private String[] names = new String[0];
    private int focused = NONE;
    private int hovered = NONE;

    ScoreAccessibilityView(FileActivity activity) {
        super(activity);
        owner = activity;
        manager = activity.getSystemService(AccessibilityManager.class);
        setFocusable(false);
        setClickable(false);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);
    }

    private int row(int id) {
        for (int i = 0; i < names.length; ++i) {
            if (controls[i * STRIDE] == id) {
                return i;
            }
        }
        return -1;
    }

    private Rect boundsAt(int i) {
        int base = i * STRIDE;
        return new Rect(controls[base + 1], controls[base + 2], controls[base + 3], controls[base + 4]);
    }

    void update(int[] nextControls, String[] nextNames) {
        if (nextControls.length != nextNames.length * STRIDE) {
            return;
        }
        if (Arrays.equals(controls, nextControls) && Arrays.equals(names, nextNames)) {
            return;
        }
        // Pixel-level motion of a panel does not invalidate TalkBack's current traversal.
        boolean changed = !Arrays.equals(names, nextNames) || nextControls.length != controls.length;
        for (int i = 0; !changed && i < controls.length; i += STRIDE) {
            changed = controls[i] != nextControls[i] || controls[i + 5] != nextControls[i + 5];
        }
        controls = nextControls;
        names = nextNames;
        if (row(focused) < 0) {
            focused = NONE;
        }
        if (row(hovered) < 0) {
            hovered = NONE;
        }
        if (changed && manager != null && manager.isEnabled()) {
            AccessibilityEvent event = AccessibilityEvent.obtain(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
            event.setContentChangeTypes(AccessibilityEvent.CONTENT_CHANGE_TYPE_SUBTREE);
            event.setSource(this);
            event.setPackageName(getContext().getPackageName());
            event.setClassName(getClass().getName());
            send(event);
        }
    }

    private void send(AccessibilityEvent event) {
        ViewParent parent = getParent();
        if (parent != null) {
            parent.requestSendAccessibilityEvent(this, event);
        }
    }

    private void sendVirtual(int id, int type) {
        int index = row(id);
        if (index < 0) {
            return;
        }
        AccessibilityEvent event = AccessibilityEvent.obtain(type);
        event.setSource(this, id);
        event.setPackageName(getContext().getPackageName());
        event.setClassName("android.widget.Button");
        event.setEnabled(true);
        event.getText().add(names[index]);
        send(event);
    }

    private final AccessibilityNodeProvider provider = new AccessibilityNodeProvider() {
        @Override public AccessibilityNodeInfo createAccessibilityNodeInfo(int id) {
            if (id == View.NO_ID) {
                AccessibilityNodeInfo host = AccessibilityNodeInfo.obtain(ScoreAccessibilityView.this);
                onInitializeAccessibilityNodeInfo(host);
                for (int i = 0; i < names.length; ++i) {
                    host.addChild(ScoreAccessibilityView.this, controls[i * STRIDE]);
                }
                return host;
            }
            int index = row(id);
            if (index < 0) {
                return null;
            }
            AccessibilityNodeInfo node = AccessibilityNodeInfo.obtain();
            node.setSource(ScoreAccessibilityView.this, id);
            node.setParent(ScoreAccessibilityView.this);
            node.setPackageName(getContext().getPackageName());
            node.setClassName("android.widget.Button");
            node.setText(names[index]);
            node.setEnabled(true);
            node.setFocusable(true);
            node.setClickable(true);
            node.setSelected(controls[index * STRIDE + 5] != 0);
            Rect bounds = boundsAt(index);
            node.setBoundsInParent(bounds);
            int[] location = new int[2];
            getLocationOnScreen(location);
            bounds.offset(location[0], location[1]);
            node.setBoundsInScreen(bounds);
            node.setVisibleToUser(isShown());
            node.setAccessibilityFocused(focused == id);
            node.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_CLICK);
            node.addAction(focused == id ? AccessibilityNodeInfo.AccessibilityAction.ACTION_CLEAR_ACCESSIBILITY_FOCUS
                                         : AccessibilityNodeInfo.AccessibilityAction.ACTION_ACCESSIBILITY_FOCUS);
            return node;
        }

        @Override public AccessibilityNodeInfo findFocus(int focus) {
            return focus == AccessibilityNodeInfo.FOCUS_ACCESSIBILITY && focused != NONE ? createAccessibilityNodeInfo(focused) : null;
        }

        @Override public boolean performAction(int id, int action, Bundle arguments) {
            if (row(id) < 0 || manager == null || !manager.isEnabled()) {
                return false;
            }
            if (action == AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS && focused != id) {
                sendVirtual(focused, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                focused = id;
                owner.focusAccessibleControl(id);
                sendVirtual(id, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUSED);
                return true;
            }
            if (action == AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS && focused == id) {
                focused = NONE;
                owner.focusAccessibleControl(NONE);
                sendVirtual(id, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                return true;
            }
            if (action == AccessibilityNodeInfo.ACTION_CLICK) {
                boolean accepted = owner.activateAccessibleControl(id);
                if (accepted) {
                    sendVirtual(id, AccessibilityEvent.TYPE_VIEW_CLICKED);
                }
                return accepted;
            }
            return false;
        }
    };

    @Override public AccessibilityNodeProvider getAccessibilityNodeProvider() {
        return provider;
    }

    @Override public boolean dispatchHoverEvent(MotionEvent event) {
        if (manager == null || !manager.isTouchExplorationEnabled()) {
            return false;
        }
        int action = event.getActionMasked();
        int id = NONE;
        if (action == MotionEvent.ACTION_HOVER_ENTER || action == MotionEvent.ACTION_HOVER_MOVE) {
            final int x = (int) event.getX();
            final int y = (int) event.getY();
            for (int i = 0; i < names.length; ++i) {
                if (boundsAt(i).contains(x, y)) {
                    id = controls[i * STRIDE];
                    break;
                }
            }
        } else if (action != MotionEvent.ACTION_HOVER_EXIT) {
            return false;
        }
        if (id != hovered) {
            sendVirtual(id, AccessibilityEvent.TYPE_VIEW_HOVER_ENTER);
            sendVirtual(hovered, AccessibilityEvent.TYPE_VIEW_HOVER_EXIT);
            hovered = id;
        }
        return true;
    }
}
