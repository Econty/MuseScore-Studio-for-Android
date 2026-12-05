// SPDX-License-Identifier: GPL-3.0-only
package org.musescore.studio.androidport;

import android.Manifest;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothManager;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.content.pm.PackageManager;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiManager;
import android.media.midi.MidiOutputPort;
import android.media.midi.MidiReceiver;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelUuid;
import java.io.IOException;
import java.util.Arrays;
import java.util.Collections;

final class AndroidMidiInput {
    static final int REQUEST_MIDI_BLUETOOTH = 0x4210;
    private static final ParcelUuid MIDI_SERVICE = ParcelUuid.fromString("03b80e5a-ede8-4b33-a751-6ce34ec4c700");

    private final FileActivity activity;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final MidiManager manager;
    private MidiManager.DeviceCallback deviceCallback;
    private MidiDevice device;
    private MidiOutputPort output;
    private BluetoothLeScanner scanner;
    private ScanCallback scanCallback;
    private int mode;
    private int generation;
    private boolean opening;

    AndroidMidiInput(FileActivity activity) {
        this.activity = activity;
        manager = (MidiManager) activity.getSystemService(Context.MIDI_SERVICE);
    }

    void connect(int requested) {
        stop();
        mode = requested;
        if (manager == null) {
            activity.deliverMidiStatus("Android MIDI is unavailable");
        } else if (mode == 1 || mode == 2) {
            watchDevices();
            if (mode == 1) {
                findUsb();
            } else {
                connectBluetooth(true);
            }
        } else {
            activity.deliverMidiStatus("MIDI input disconnected");
        }
    }

    private void watchDevices() {
        deviceCallback = new MidiManager.DeviceCallback() {
            @Override public void onDeviceAdded(MidiDeviceInfo info) {
                openUsb(info);
            }
            @Override public void onDeviceRemoved(MidiDeviceInfo info) {
                if (device != null && device.getInfo().getId() == info.getId()) {
                    closePort();
                    if (mode == 1) {
                        findUsb();
                    } else {
                        activity.deliverMidiStatus("Bluetooth MIDI disconnected");
                    }
                }
            }
        };
        manager.registerDeviceCallback(deviceCallback, main);
    }

    private void findUsb() {
        activity.deliverMidiStatus("Waiting for a USB MIDI keyboard");
        for (MidiDeviceInfo info : manager.getDevices()) {
            openUsb(info);
            if (opening) {
                break;
            }
        }
    }

    private void openUsb(MidiDeviceInfo info) {
        if (mode != 1 || device != null || opening || info.getType() != MidiDeviceInfo.TYPE_USB || info.getOutputPortCount() == 0) {
            return;
        }
        opening = true;
        final int attempt = generation;
        manager.openDevice(info, new MidiManager.OnDeviceOpenedListener() {
            @Override public void onDeviceOpened(MidiDevice opened) {
                openPort(opened, attempt);
            }
        }, main);
    }

    void bluetoothPermissionResult() {
        if (mode == 2) {
            connectBluetooth(false);
        }
    }

    private void connectBluetooth(boolean requestPermission) {
        String[] permissions = Build.VERSION.SDK_INT >= 31
                ? new String[] { Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT }
                : new String[] { Manifest.permission.ACCESS_FINE_LOCATION };
        for (String permission : permissions) {
            if (activity.checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) {
                if (requestPermission) {
                    activity.requestPermissions(permissions, REQUEST_MIDI_BLUETOOTH);
                } else {
                    activity.deliverMidiStatus("Bluetooth MIDI permission denied");
                }
                return;
            }
        }
        BluetoothManager bluetooth = (BluetoothManager) activity.getSystemService(Context.BLUETOOTH_SERVICE);
        BluetoothAdapter adapter = bluetooth == null ? null : bluetooth.getAdapter();
        try {
            scanner = adapter == null ? null : adapter.getBluetoothLeScanner();
            if (scanner == null) {
                activity.deliverMidiStatus("Turn on Bluetooth to find a MIDI keyboard");
                return;
            }
            final int attempt = generation;
            scanCallback = new ScanCallback() {
                @Override public void onScanResult(int callbackType, ScanResult result) {
                    if (attempt == generation && scanCallback == this) {
                        openBluetooth(result.getDevice(), attempt);
                    }
                }
                @Override public void onScanFailed(int error) {
                    if (attempt == generation && scanCallback == this) {
                        stopScan();
                        activity.deliverMidiStatus("Bluetooth MIDI scan failed");
                    }
                }
            };
            scanner.startScan(Collections.singletonList(new ScanFilter.Builder().setServiceUuid(MIDI_SERVICE).build()),
                              new ScanSettings.Builder().build(), scanCallback);
            main.postDelayed(new Runnable() {
                @Override public void run() {
                    if (attempt == generation && scanCallback != null) {
                        stopScan();
                        activity.deliverMidiStatus("No Bluetooth MIDI keyboard found");
                    }
                }
            }, 12000);
            activity.deliverMidiStatus("Searching for a Bluetooth MIDI keyboard…");
        } catch (SecurityException error) {
            stopScan();
            activity.deliverMidiStatus("Bluetooth MIDI permission denied");
        }
    }

    private void openBluetooth(BluetoothDevice remote, final int attempt) {
        stopScan();
        opening = true;
        try {
            manager.openBluetoothDevice(remote, new MidiManager.OnDeviceOpenedListener() {
                @Override public void onDeviceOpened(MidiDevice opened) {
                    openPort(opened, attempt);
                }
            }, main);
        } catch (SecurityException error) {
            opening = false;
            activity.deliverMidiStatus("Bluetooth MIDI permission denied");
        }
    }

    private void openPort(MidiDevice opened, final int attempt) {
        if (attempt != generation || mode == 0) {
            closeDevice(opened);
            return;
        }
        opening = false;
        if (opened != null) {
            for (int index = 0; index < opened.getInfo().getOutputPortCount(); ++index) {
                MidiOutputPort port = opened.openOutputPort(index);
                if (port == null) {
                    continue;
                }
                device = opened;
                output = port;
                port.connect(new MidiReceiver(1024) {
                    @Override public void onSend(byte[] bytes, int offset, int count, long timestamp) {
                        final byte[] packet = Arrays.copyOfRange(bytes, offset, offset + count);
                        main.post(new Runnable() {
                            @Override public void run() {
                                if (attempt == generation && output == port) {
                                    activity.deliverMidiBytes(packet);
                                }
                            }
                        });
                    }
                });
                String name = opened.getInfo().getProperties().getString(MidiDeviceInfo.PROPERTY_NAME);
                activity.deliverMidiStatus(name == null ? "MIDI input connected" : "Connected · " + name);
                return;
            }
        }
        closeDevice(opened);
        activity.deliverMidiStatus("Could not open the MIDI input");
    }

    private void stopScan() {
        final ScanCallback callback = scanCallback;
        scanCallback = null;
        if (scanner != null && callback != null) {
            try {
                scanner.stopScan(callback);
            } catch (SecurityException ignored) {
            }
        }
        scanner = null;
    }

    void stop() {
        ++generation;
        mode = 0;
        opening = false;
        stopScan();
        if (deviceCallback != null) {
            manager.unregisterDeviceCallback(deviceCallback);
            deviceCallback = null;
        }
        closePort();
    }

    private void closePort() {
        if (output != null) {
            try {
                output.close();
            } catch (IOException ignored) {
            }
            output = null;
        }
        closeDevice(device);
        device = null;
        activity.deliverMidiBytes(null);
    }

    private static void closeDevice(MidiDevice value) {
        if (value != null) {
            try {
                value.close();
            } catch (IOException ignored) {
            }
        }
    }
}
