package com.example.quserial;

import android.content.Context;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;
import android.util.Log;

import com.hoho.android.usbserial.driver.UsbSerialDriver;
import com.hoho.android.usbserial.driver.UsbSerialPort;
import com.hoho.android.usbserial.driver.UsbSerialProber;

public class UsbSerialHelper {

    private static final String TAG = "UsbSerialHelper";
    private static Context ctx;
    private static UsbSerialPort port;
    private static boolean mockMode = false;

    // ---------- 初始化 ----------
    public static void init(Context context) {
        if (context == null) return;
        ctx = context.getApplicationContext() != null
                ? context.getApplicationContext() : context;
        Log.i(TAG, "init ok");
    }

    // ---------- 阶段1：设备枚举 ----------
    // ★ 返回 String[]，JNI签名()[Ljava/lang/String; 与C++一致
    // 格式 "vid:pid|名称"
    public static String[] getDevices() {
        java.util.List<String> result = new java.util.ArrayList<>();
        try {
            UsbManager usb = (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
            java.util.List<UsbSerialDriver> drivers =
                    UsbSerialProber.getDefaultProber().findAllDrivers(usb);
            for (UsbSerialDriver d : drivers) {
                UsbDevice dev = d.getDevice();
                result.add(String.format("%04x:%04x|%s",
                        dev.getVendorId(), dev.getProductId(), dev.getProductName()));
            }
        } catch (Exception e) {
            Log.e(TAG, "getDevices error", e);
        }
        return result.toArray(new String[0]);
    }

    public static void setMockMode(boolean m) { mockMode = m; }

    // ---------- 阶段2：权限申请 ----------
    public static void requestPermission(String vidPid) {
        UsbSerialDriver d = findDriver(vidPid);
        if (d == null || ctx == null) return;
        UsbManager usb = (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
        if (!usb.hasPermission(d.getDevice())) {
            usb.requestPermission(d.getDevice(), null);
        }
    }

    // ---------- 阶段2：打开（异常分级，返回 "OK" 或 "CODE|详情"） ----------
    public static String openPort(String vidPid, int baudRate) {
        close();
        try {
            UsbSerialDriver driver = findDriver(vidPid);
            if (driver == null) return "E_NO_DEV|设备未连接或芯片不支持";

            UsbManager usb = (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
            if (!usb.hasPermission(driver.getDevice()))
                return "E_PERM|USB权限未授予，请点击刷新后重试";

            port = driver.getPorts().get(0);
            port.open(usb.openDevice(driver.getDevice()));
            port.setParameters(baudRate, 8, 1, 0); // 8N1
            Log.i(TAG, "port opened " + vidPid + "@" + baudRate);
            return "OK";
        } catch (SecurityException e) {
            port = null;
            return "E_PERM|权限拒绝: " + e.getMessage();
        } catch (Exception e) {
            port = null;
            return "E_IO|" + e.getClass().getSimpleName() + ": " + e.getMessage();
        }
    }

    public static void close() {
        try { if (port != null) port.close(); }
        catch (Exception ignored) { }
        finally { port = null; }
    }

    public static boolean isConnected() { return port != null; }

    // ---------- 阶段3：读写 ----------

    /**
     * ★ 读取串口原始字节，返回 HEX 文本形式的 ASCII 字节。
     * 例如收到 0xA5 0x5A 时，返回的字节内容是 'A','5',' ','5','A',' '
     * （全在ASCII可打印范围 0x20~0x7E，C++层无论用UTF-8还是Latin1转字符串都不会损坏）。
     * QML端 onIncomingData 拿到的字符串就是 "A5 5A ..."，直接喂给协议解析器。
     */
    public static byte[] read(int timeoutMs) {
        try {
            if (port == null) return new byte[0];
            byte[] buf = new byte[512];
            int n = port.read(buf, timeoutMs);
            if (n <= 0) return new byte[0];

            // 原始字节 → "XX "HEX文本 → ASCII字节返回（保持byte[]签名，C++无需改动）
            StringBuilder hex = new StringBuilder(n * 3);
            for (int i = 0; i < n; i++) {
                hex.append(String.format("%02X ", buf[i] & 0xFF));
            }
            return hex.toString().getBytes("ISO-8859-1");
        } catch (Exception e) {
            return new byte[0];
        }
    }

    /**
     * ★ 接收QML传来的HEX文本（如 "A5 5A 02 01"，可含空格/换行、大小写均可），
     * 还原为二进制字节写入串口。
     */
    public static boolean writeText(String hexData) {
        try {
            if (port == null) return false;

            String clean = hexData.replaceAll("[^0-9a-fA-F]", "");
            if (clean.length() < 2 || clean.length() % 2 != 0) {
                Log.e(TAG, "writeText: HEX长度必须为偶数, len=" + clean.length());
                return false;
            }
            byte[] out = new byte[clean.length() / 2];
            for (int i = 0; i < out.length; i++) {
                out[i] = (byte) Integer.parseInt(clean.substring(i * 2, i * 2 + 2), 16);
            }
            port.write(out, 1000);
            return true;
        } catch (Exception e) {
            Log.e(TAG, "write error", e);
            return false;
        }
    }

    // ---------- 工具 ----------
    private static UsbSerialDriver findDriver(String vidPid) {
        try {
            String[] p = vidPid.split("\\|")[0].split(":");
            int vid = Integer.parseInt(p[0].trim(), 16);
            int pid = Integer.parseInt(p[1].trim(), 16);
            UsbManager usb = (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
            for (UsbSerialDriver d : UsbSerialProber.getDefaultProber().findAllDrivers(usb)) {
                if (d.getDevice().getVendorId() == vid
                        && d.getDevice().getProductId() == pid) return d;
            }
        } catch (Exception e) {
            Log.e(TAG, "findDriver error", e);
        }
        return null;
    }
}
