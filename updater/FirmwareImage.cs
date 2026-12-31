using System;
using System.Collections.Generic;
using System.IO;

namespace VrxUpdater
{
    public class FirmwareException : Exception { public FirmwareException(string m) : base(m) { } }

    /// <summary>Reads an Intel HEX file and refuses anything that isn't a sensible program for this receiver.</summary>
    public class FirmwareImage
    {
        // Below Start is SpeedyBee's bootloader: we have no copy, so nothing may ever be written there.
        // From End up are the saved settings (ours at 0x08018000, stock's at 0x08019000).
        public const uint Start = 0x08005000, End = 0x08018000;
        public const int BlockSize = 2048;   // the official updater pads to 2 KB with FF, so we do too

        public byte[] Data { get; private set; }   // whole 2 KB blocks from Start
        public int ProgramSize { get; private set; }

        public static FirmwareImage Load(string path) { return Parse(File.ReadAllLines(path)); }

        public static FirmwareImage Parse(IEnumerable<string> lines)
        {
            var mem = new byte[End - Start];
            var used = new bool[mem.Length];
            for (int i = 0; i < mem.Length; i++) mem[i] = 0xFF;
            uint upper = 0, highest = 0;
            bool ended = false;
            int n = 0;
            foreach (var raw in lines)
            {
                n++;
                var line = raw.Trim();
                if (line.Length == 0) continue;
                if (ended) throw new FirmwareException("Line " + n + " comes after the end marker.");
                var b = Decode(line, n);
                uint offset = (uint)(b[1] << 8 | b[2]);
                switch (b[3])
                {
                    case 0:
                        for (int i = 0; i < b[0]; i++)
                        {
                            ulong a = (ulong)upper + offset + (uint)i;
                            if (a < Start) throw new FirmwareException(string.Format("This file wants to write to 0x{0:X8}, where the receiver's update mode lives.", a));
                            if (a >= End) throw new FirmwareException(string.Format("This file wants to write to 0x{0:X8}, past the space for firmware.", a));
                            int at = (int)(a - Start);
                            if (used[at]) throw new FirmwareException(string.Format("This file writes to 0x{0:X8} twice.", a));
                            used[at] = true;
                            mem[at] = b[4 + i];
                            if (at + 1 > highest) highest = (uint)at + 1;
                        }
                        break;
                    case 1: ended = true; break;
                    case 4:
                        if (b[0] != 2) throw new FirmwareException("Line " + n + " is damaged.");
                        upper = (uint)(b[4] << 24 | b[5] << 16);
                        break;
                    case 3: case 5: break;   // start address, not needed
                    default: throw new FirmwareException("Line " + n + " has a type this updater doesn't handle.");
                }
            }
            if (!ended) throw new FirmwareException("The file is cut short: it has no end marker.");
            if (highest < 8 || !used[0]) throw new FirmwareException(string.Format("The program doesn't start at 0x{0:X8}.", Start));

            // First two words of any Cortex-M program: stack address, then where to start running.
            uint stack = BitConverter.ToUInt32(mem, 0), reset = BitConverter.ToUInt32(mem, 4);
            if (stack <= 0x20000000 || stack > 0x20008000 || (stack & 3) != 0 || (reset & 1) == 0 || reset < Start || reset >= Start + highest)
                throw new FirmwareException("This doesn't look like firmware for this receiver.");

            var data = new byte[(highest + BlockSize - 1) / BlockSize * BlockSize];
            Array.Copy(mem, data, data.Length);
            return new FirmwareImage { Data = data, ProgramSize = (int)highest };
        }

        static byte[] Decode(string line, int n)
        {
            if (line[0] != ':' || line.Length < 11 || line.Length % 2 == 0) throw new FirmwareException("Line " + n + " isn't Intel HEX.");
            var b = new byte[(line.Length - 1) / 2];
            int sum = 0;
            for (int i = 0; i < b.Length; i++)
            {
                int hi = Uri.IsHexDigit(line[1 + 2 * i]) ? Uri.FromHex(line[1 + 2 * i]) : -1;
                int lo = Uri.IsHexDigit(line[2 + 2 * i]) ? Uri.FromHex(line[2 + 2 * i]) : -1;
                if (hi < 0 || lo < 0) throw new FirmwareException("Line " + n + " isn't Intel HEX.");
                b[i] = (byte)(hi << 4 | lo);
                sum += b[i];
            }
            if (b.Length != b[0] + 5 || (sum & 0xFF) != 0) throw new FirmwareException("Line " + n + " is damaged (its checksum doesn't match).");
            return b;
        }
    }
}
