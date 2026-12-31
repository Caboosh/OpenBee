using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace VrxUpdater
{
    /// <summary>The receiver in update mode: a USB HID device, VID 2E3C PID AF01.</summary>
    public sealed class HidLink : ILink
    {
        const string Id = "vid_2e3c&pid_af01";

        readonly FileStream stream;
        readonly int inLen, outLen;
        readonly BlockingCollection<byte[]> replies = new BlockingCollection<byte[]>();
        volatile bool closed;

        public int MaxPayload { get { return outLen - 1; } }

        /// <summary>Paths of all receivers in update mode. Doesn't open them.</summary>
        public static List<string> Find()
        {
            var found = new List<string>();
            Guid hid;
            HidD_GetHidGuid(out hid);
            IntPtr set = SetupDiGetClassDevs(ref hid, IntPtr.Zero, IntPtr.Zero, 0x12);   // present, device interfaces
            if (set == new IntPtr(-1)) return found;
            try
            {
                var item = new InterfaceData { Size = Marshal.SizeOf(typeof(InterfaceData)) };
                for (uint i = 0; SetupDiEnumDeviceInterfaces(set, IntPtr.Zero, ref hid, i, ref item); i++)
                {
                    int need;
                    SetupDiGetDeviceInterfaceDetail(set, ref item, IntPtr.Zero, 0, out need, IntPtr.Zero);
                    if (need <= 4) continue;
                    IntPtr buf = Marshal.AllocHGlobal(need);
                    try
                    {
                        // Size of the fixed part of SP_DEVICE_INTERFACE_DETAIL_DATA_W, which depends on 32 or 64 bit.
                        Marshal.WriteInt32(buf, IntPtr.Size == 8 ? 8 : 6);
                        if (!SetupDiGetDeviceInterfaceDetail(set, ref item, buf, need, out need, IntPtr.Zero)) continue;
                        string path = Marshal.PtrToStringUni(buf + 4);
                        if (path.IndexOf(Id, StringComparison.OrdinalIgnoreCase) >= 0) found.Add(path);
                    }
                    finally { Marshal.FreeHGlobal(buf); }
                }
            }
            finally { SetupDiDestroyDeviceInfoList(set); }
            return found;
        }

        public HidLink(string path)
        {
            // Not shared, so two updaters can't write to it at once.
            var h = CreateFile(path, 0xC0000000, 0, IntPtr.Zero, 3, 0x40000000, IntPtr.Zero);
            if (h.IsInvalid) throw new FlashException("Windows wouldn't open the receiver (error " + Marshal.GetLastWin32Error() + "). Close SpeedyBee's updater if it's open, then try again.");
            IntPtr pre;
            Caps caps;
            if (!HidD_GetPreparsedData(h, out pre)) { h.Dispose(); throw new FlashException("Windows couldn't read the receiver's USB details."); }
            int status = HidP_GetCaps(pre, out caps);
            HidD_FreePreparsedData(pre);
            inLen = caps.InputReportByteLength;
            outLen = caps.OutputReportByteLength;
            if (status != 0x00110000 || inLen < 9 || outLen < 9) { h.Dispose(); throw new FlashException("The receiver's USB details aren't what this updater expects."); }
            stream = new FileStream(h, FileAccess.ReadWrite, 1, true);   // buffer smaller than a report, so nothing is held back
            Listen();
        }

        void Listen()
        {
            var b = new byte[inLen];
            stream.BeginRead(b, 0, inLen, ar =>
            {
                try
                {
                    int n = stream.EndRead(ar);
                    if (n <= 0) { closed = true; return; }
                    var r = new byte[n - 1];
                    Array.Copy(b, 1, r, 0, r.Length);
                    replies.Add(r);
                    Listen();
                }
                catch (Exception) { closed = true; }   // unplugged or closed
            }, null);
        }

        public void Send(byte[] payload)
        {
            byte[] old;
            while (replies.TryTake(out old)) { }
            var b = new byte[outLen];   // b[0] is the report number, 0
            payload.CopyTo(b, 1);
            try
            {
                var ar = stream.BeginWrite(b, 0, outLen, null, null);
                if (!ar.AsyncWaitHandle.WaitOne(5000)) throw new FlashException("The receiver stopped accepting data.");
                stream.EndWrite(ar);
            }
            catch (IOException) { throw new FlashException("Lost the USB connection to the receiver."); }
            catch (ObjectDisposedException) { throw new FlashException("Lost the USB connection to the receiver."); }
            catch (OperationCanceledException) { throw new FlashException("Lost the USB connection to the receiver."); }
        }

        public byte[] Receive(int timeoutMs)
        {
            byte[] r;
            for (int waited = 0; ; waited += 50)
            {
                if (replies.TryTake(out r, Math.Min(50, Math.Max(0, timeoutMs - waited)))) return r;
                if (closed && !replies.TryTake(out r)) throw new FlashException("Lost the USB connection to the receiver.");
                if (r != null) return r;
                if (waited + 50 >= timeoutMs) return null;
            }
        }

        public void Dispose()
        {
            closed = true;
            CancelIoEx(stream.SafeFileHandle, IntPtr.Zero);   // stop the waiting read before closing
            try { stream.Dispose(); } catch (IOException) { }
        }

        [StructLayout(LayoutKind.Sequential)]
        struct InterfaceData { public int Size; public Guid Class; public int Flags; public IntPtr Reserved; }

        [StructLayout(LayoutKind.Sequential)]
        struct Caps
        {
            public ushort Usage, UsagePage, InputReportByteLength, OutputReportByteLength, FeatureReportByteLength;
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 27)] public ushort[] Rest;   // 17 reserved, 10 counts
        }

        [DllImport("hid.dll")] static extern void HidD_GetHidGuid(out Guid g);
        [DllImport("hid.dll")] [return: MarshalAs(UnmanagedType.U1)] static extern bool HidD_GetPreparsedData(SafeFileHandle h, out IntPtr data);
        [DllImport("hid.dll")] [return: MarshalAs(UnmanagedType.U1)] static extern bool HidD_FreePreparsedData(IntPtr data);
        [DllImport("hid.dll")] static extern int HidP_GetCaps(IntPtr data, out Caps caps);
        [DllImport("setupapi.dll", EntryPoint = "SetupDiGetClassDevsW")] static extern IntPtr SetupDiGetClassDevs(ref Guid g, IntPtr enumerator, IntPtr parent, uint flags);
        [DllImport("setupapi.dll")] static extern bool SetupDiDestroyDeviceInfoList(IntPtr set);
        [DllImport("setupapi.dll")] static extern bool SetupDiEnumDeviceInterfaces(IntPtr set, IntPtr dev, ref Guid g, uint index, ref InterfaceData data);
        [DllImport("setupapi.dll", EntryPoint = "SetupDiGetDeviceInterfaceDetailW")] static extern bool SetupDiGetDeviceInterfaceDetail(IntPtr set, ref InterfaceData data, IntPtr detail, int size, out int need, IntPtr dev);
        [DllImport("kernel32.dll")] static extern bool CancelIoEx(SafeFileHandle h, IntPtr overlapped);
        [DllImport("kernel32.dll", EntryPoint = "CreateFileW", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern SafeFileHandle CreateFile(string name, uint access, uint share, IntPtr security, uint how, uint flags, IntPtr template);
    }
}
