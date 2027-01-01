/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Check an ordinary Windows Forms program before and after the patches (unfinished)
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Drawing; using System.Windows.Forms;
static class P { static int bad, all; static void C(string n, bool ok) { all++; if (!ok) { bad++; Console.WriteLine("FAIL " + n); } }
  [STAThread] static int Main() { Application.EnableVisualStyles(); var f = new Form { Text = "test", ClientSize = new Size(400, 300) }; int clicks = 0, ticks = 0, paints = 0;
    var b = new Button { Text = "Go", Location = new Point(10, 10) }; b.Click += delegate { clicks++; }; var t = new TextBox { Location = new Point(10, 50), Width = 200 }; var l = new ListView { Location = new Point(10, 90), Size = new Size(300, 100), View = View.Details }; l.Columns.Add("A"); l.Items.Add("one"); l.Items.Add("two");
    var g = new DataGridView { Location = new Point(10, 200), Size = new Size(300, 80) }; g.Columns.Add("x", "X"); g.Rows.Add("1"); f.Controls.AddRange(new Control[] { b, t, l, g }); f.Paint += delegate { paints++; };
    var m = new Timer { Interval = 200 }; m.Tick += delegate { ticks++; if (ticks == 1) { b.PerformClick(); t.Text = "abc"; t.SelectAll(); t.Copy(); } if (ticks == 2) { C("text", t.Text == "abc" && t.SelectedText == "abc"); C("clipboard", Clipboard.GetText() == "abc"); C("list", l.Items.Count == 2); C("grid", (string)g.Rows[0].Cells[0].Value == "1"); using (var i = new Bitmap(f.Width, f.Height)) { f.DrawToBitmap(i, new Rectangle(Point.Empty, f.Size)); var c = i.GetPixel(200, 60); C("drawn", c.A == 255); } f.Close(); } }; m.Start(); Application.Run(f);
    C("click", clicks == 1); C("paint", paints > 0); Console.WriteLine("winforms {0}: {1} checks, {2} failures", IntPtr.Size * 8, all, bad); return bad; } }
