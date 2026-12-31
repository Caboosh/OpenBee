using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace VrxUpdater
{
    public class MainForm : Form
    {
        class Entry
        {
            public string Path;
            public override string ToString() { return System.IO.Path.GetFileName(Path); }
        }

        readonly ComboBox files = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Fill };
        readonly Button browse = new Button { Text = "Browse...", AutoSize = true };
        readonly Label status = new Label { AutoSize = true, Margin = new Padding(3, 8, 3, 8) };
        readonly Button check = new Button { Text = "Check receiver", AutoSize = true };
        readonly Button flash = new Button { Text = "Flash", AutoSize = true, Font = new Font(SystemFonts.MessageBoxFont, FontStyle.Bold) };
        readonly ProgressBar bar = new ProgressBar { Dock = DockStyle.Fill };
        readonly TextBox logBox = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Dock = DockStyle.Fill, BackColor = SystemColors.Window };
        readonly System.Windows.Forms.Timer poll = new System.Windows.Forms.Timer { Interval = 700 };
        List<string> receivers = new List<string>();
        bool busy;

        public MainForm(string file)
        {
            Text = "OpenBee VRX updater";
            Font = SystemFonts.MessageBoxFont;
            AutoScaleDimensions = new SizeF(96, 96);
            AutoScaleMode = AutoScaleMode.Dpi;
            ClientSize = new Size(520, 360);
            MinimumSize = new Size(420, 320);
            StartPosition = FormStartPosition.CenterScreen;
            AllowDrop = true;

            var top = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 6, Padding = new Padding(10) };
            top.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            top.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            for (int i = 0; i < 5; i++) top.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            top.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            var heading = new Label { Text = "Firmware", AutoSize = true };
            top.Controls.Add(heading, 0, 0); top.SetColumnSpan(heading, 2);
            top.Controls.Add(files, 0, 1); top.Controls.Add(browse, 1, 1);
            top.Controls.Add(status, 0, 2); top.SetColumnSpan(status, 2);
            var buttons = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0) };
            buttons.Controls.Add(flash); buttons.Controls.Add(check);
            top.Controls.Add(buttons, 0, 3); top.SetColumnSpan(buttons, 2);
            top.Controls.Add(bar, 0, 4); top.SetColumnSpan(bar, 2);
            top.Controls.Add(logBox, 0, 5); top.SetColumnSpan(logBox, 2);
            Controls.Add(top);

            foreach (var p in NearbyFirmware()) files.Items.Add(new Entry { Path = p });
            if (files.Items.Count > 0) files.SelectedIndex = 0;
            if (file != null) Choose(file);

            browse.Click += (s, e) =>
            {
                using (var d = new OpenFileDialog { Title = "Choose firmware", Filter = "Firmware (*.hex)|*.hex" })
                    if (d.ShowDialog(this) == DialogResult.OK) Choose(d.FileName);
            };
            files.SelectedIndexChanged += (s, e) => UpdateButtons();
            check.Click += (s, e) => Run(null);
            flash.Click += (s, e) => Flash();
            DragEnter += (s, e) => e.Effect = !busy && Dropped(e) != null ? DragDropEffects.Copy : DragDropEffects.None;
            DragDrop += (s, e) => { if (!busy && Dropped(e) != null) Choose(Dropped(e)); };
            FormClosing += (s, e) =>
            {
                if (!busy) return;
                e.Cancel = true;
                Log("Still working. Close this window when it has finished.");
            };
            poll.Tick += (s, e) => Look();
            Shown += (s, e) => { Look(); poll.Start(); };
            UpdateButtons();
        }

        static string Dropped(DragEventArgs e)
        {
            var p = e.Data.GetData(DataFormats.FileDrop) as string[];
            return p != null && p.Length == 1 && p[0].EndsWith(".hex", StringComparison.OrdinalIgnoreCase) ? p[0] : null;
        }

        /// <summary>Hex files beside the program: ours first, newest version at the top, then the rest.</summary>
        static IEnumerable<string> NearbyFirmware()
        {
            return Order(Directory.GetFiles(AppDomain.CurrentDomain.BaseDirectory, "*.hex"));
        }

        public static IEnumerable<string> Order(IEnumerable<string> paths)
        {
            return paths.Select(p => new { p, m = Regex.Match(Path.GetFileName(p), @"^(openbee|custom)-vrx-(\d+)\.(\d+)", RegexOptions.IgnoreCase) })
                .OrderByDescending(x => x.m.Success)
                .ThenByDescending(x => x.m.Success ? int.Parse(x.m.Groups[2].Value) : 0)
                .ThenByDescending(x => x.m.Success ? int.Parse(x.m.Groups[3].Value) : 0)
                .ThenByDescending(x => x.m.Groups[1].Value, StringComparer.OrdinalIgnoreCase)  // same version: openbee before custom, its old name
                .ThenBy(x => x.p, StringComparer.OrdinalIgnoreCase).Select(x => x.p);
        }

        void Choose(string path)
        {
            path = Path.GetFullPath(path);
            var e = files.Items.Cast<Entry>().FirstOrDefault(x => string.Equals(x.Path, path, StringComparison.OrdinalIgnoreCase));
            if (e == null) { e = new Entry { Path = path }; files.Items.Insert(0, e); }
            files.SelectedItem = e;
        }

        void Look()
        {
            if (busy) return;
            try { receivers = HidLink.Find(); }
            catch (Exception ex) { poll.Stop(); receivers.Clear(); Log("Couldn't look for USB devices: " + ex.Message); }
            UpdateButtons();
        }

        void UpdateButtons()
        {
            bool one = receivers.Count == 1;
            if (!busy)
            {
                status.Text = one ? "Receiver found in update mode." :
                    receivers.Count > 1 ? "More than one receiver found. Leave just one plugged in." :
                    "No receiver yet. Hold its button while you plug in the USB cable.";
                status.ForeColor = one ? Color.Green : SystemColors.ControlText;
            }
            check.Enabled = one && !busy;
            flash.Enabled = one && !busy && files.SelectedItem != null;
            files.Enabled = browse.Enabled = !busy;
        }

        void Flash()
        {
            var e = (Entry)files.SelectedItem;
            FirmwareImage image;
            try { image = FirmwareImage.Load(e.Path); }   // read again every time, in case it was rebuilt
            catch (Exception ex) { Log("Can't use " + e + ": " + ex.Message + " Nothing was written."); return; }
            Log("Flashing " + e + " (" + image.ProgramSize.ToString("N0") + " bytes). Don't unplug the receiver.");
            Run(image);
        }

        void Run(FirmwareImage image)
        {
            string path = receivers[0];
            busy = true;
            bar.Value = 0;
            status.Text = image == null ? "Checking..." : "Flashing. Don't unplug the receiver.";
            status.ForeColor = SystemColors.ControlText;
            UpdateButtons();
            new Thread(() =>
            {
                Flasher f = null;
                string result;
                try
                {
                    using (var link = new HidLink(path))
                    {
                        f = new Flasher(link, s => Ui(() => Log(s)), p => Ui(() => bar.Value = p));
                        if (image == null) { f.Check(); result = "Check passed. Nothing was written."; }
                        else { f.Flash(image); result = "Done."; }
                    }
                }
                catch (Exception ex)
                {
                    result = "Stopped: " + ex.Message + (f != null && f.Touched
                        ? " Leave the receiver plugged in and press Flash again. If it has gone from this window, hold its button and plug it back in."
                        : " The firmware on the receiver hasn't changed.");
                }
                Ui(() => { Log(result); busy = false; receivers.Clear(); Look(); });
            }) { IsBackground = true }.Start();
        }

        void Ui(Action a) { BeginInvoke(a); }

        void Log(string s) { logBox.AppendText(s + Environment.NewLine); }
    }
}
