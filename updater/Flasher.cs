using System;
using System.Diagnostics;
using System.Threading;

namespace VrxUpdater
{
    /// <summary>One USB report at a time, without the leading report number.</summary>
    public interface ILink : IDisposable
    {
        int MaxPayload { get; }
        void Send(byte[] payload);          // also throws away replies that arrived earlier
        byte[] Receive(int timeoutMs);      // null if nothing arrived in time
    }

    public class FlashException : Exception { public FlashException(string m) : base(m) { } }

    /// <summary>
    /// Artery's USB update protocol, in the order SpeedyBee's updater uses it. Every reply is the command
    /// followed by FF 00 (OK) or 00 FF (refused).
    /// </summary>
    public class Flasher
    {
        const byte Enter = 0xA0, Begin = 0xA1, Address = 0xA2, Data = 0xA3, Finish = 0xA4, Crc = 0xA5, Run = 0xA6, GetAddress = 0xA7;
        const int Chunk = 1024;

        readonly ILink link;
        readonly Action<string> log;
        readonly Action<int> progress;
        public int ReplyTimeoutMs = 5000, SettleMs = 2000;

        /// <summary>True once the old firmware may have been erased.</summary>
        public bool Touched { get; private set; }

        public Flasher(ILink link, Action<string> log, Action<int> progress) { this.link = link; this.log = log; this.progress = progress; }

        /// <summary>Talks to the receiver without writing any firmware.</summary>
        public void Check()
        {
            Command("start talking", Enter);
            Thread.Sleep(SettleMs);
            var r = Command("say where firmware goes", GetAddress);
            uint app = (uint)(r[4] << 24 | r[5] << 16 | r[6] << 8 | r[7]);
            if (app != FirmwareImage.Start)
                throw new FlashException(string.Format("The receiver says its firmware starts at 0x{0:X8}, not 0x{1:X8}. Nothing was written.", app, FirmwareImage.Start));
            log(string.Format("Receiver answered. Its firmware starts at 0x{0:X8}, as expected.", app));
        }

        public void Flash(FirmwareImage image)
        {
            var d = image.Data;
            progress(0);
            Check();
            Command("start the update", Begin);
            log("Writing " + d.Length / 1024 + " KB...");
            for (int at = 0; at < d.Length; at += Chunk)
            {
                Touched = true;
                Command("accept the next address", Address, Be32(FirmwareImage.Start + (uint)at));
                SendChunk(d, at);
                progress(5 + 85 * (at + Chunk) / d.Length);
            }
            Command("finish the update", Finish);

            log("Checking what was written...");
            for (int at = 0; at < d.Length; at += FirmwareImage.BlockSize)
            {
                var args = new byte[6];
                Be32(FirmwareImage.Start + (uint)at).CopyTo(args, 0);
                args[5] = FirmwareImage.BlockSize / 1024;
                var r = Command("check what was written", Crc, args);
                uint got = (uint)(r[4] << 24 | r[5] << 16 | r[6] << 8 | r[7]), want = Crc32(d, at, FirmwareImage.BlockSize);
                if (got != want)
                    throw new FlashException(string.Format("The check at 0x{0:X8} didn't match (receiver {1:X8}, file {2:X8}).", FirmwareImage.Start + at, got, want));
                progress(90 + 10 * (at + FirmwareImage.BlockSize) / d.Length);
            }
            log("Everything written matches the file.");

            try { Command("start the new firmware", Run); log("Receiver is starting the new firmware."); }
            catch (FlashException) { log("The receiver didn't confirm it was starting. Unplug it and plug it back in."); }
            progress(100);
        }

        void SendChunk(byte[] d, int at)
        {
            int room = link.MaxPayload - 4;
            for (int i = 0; i < Chunk; i += room)
            {
                int n = Math.Min(room, Chunk - i);
                var p = new byte[4 + n];
                p[0] = 0x5A; p[1] = Data; p[2] = (byte)(n >> 8); p[3] = (byte)n;
                Array.Copy(d, at + i, p, 4, n);
                link.Send(p);
            }
            Reply("store the data", Data);   // one reply per 1 KB
        }

        byte[] Command(string what, byte cmd, byte[] args = null)
        {
            var p = new byte[2 + (args == null ? 0 : args.Length)];
            p[0] = 0x5A; p[1] = cmd;
            if (args != null) args.CopyTo(p, 2);
            link.Send(p);
            return Reply(what, cmd);
        }

        byte[] Reply(string what, byte cmd)
        {
            var t = Stopwatch.StartNew();
            while (true)
            {
                int left = ReplyTimeoutMs - (int)t.ElapsedMilliseconds;
                var r = left > 0 ? link.Receive(left) : null;
                if (r == null) throw new FlashException("The receiver didn't answer when asked to " + what + ".");
                if (r.Length < 8 || r[0] != 0x5A || r[1] != cmd) continue;   // left over from something else
                if (r[2] == 0xFF && r[3] == 0x00) return r;
                throw new FlashException("The receiver refused to " + what + ".");
            }
        }

        static byte[] Be32(uint v) { return new[] { (byte)(v >> 24), (byte)(v >> 16), (byte)(v >> 8), (byte)v }; }

        /// <summary>CRC-32, polynomial 04C11DB7, top bit first, starting from FFFFFFFF, not inverted at the end.</summary>
        public static uint Crc32(byte[] d, int at, int count)
        {
            uint c = 0xFFFFFFFF;
            for (int i = 0; i < count; i++)
            {
                c ^= (uint)d[at + i] << 24;
                for (int k = 0; k < 8; k++) c = (c & 0x80000000) != 0 ? c << 1 ^ 0x04C11DB7 : c << 1;
            }
            return c;
        }
    }
}
