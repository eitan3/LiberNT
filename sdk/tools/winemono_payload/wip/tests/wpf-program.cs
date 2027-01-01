/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Check an ordinary WPF program before and after the patches (unfinished)
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Windows; using System.Windows.Controls; using System.Windows.Data; using System.Windows.Media; using System.Windows.Media.Imaging; using System.Windows.Threading; using System.Windows.Markup;
public class M { public string Name { get; set; } }
static class P { static int bad, all; static void C(string n, bool ok) { all++; if (!ok) { bad++; Console.WriteLine("FAIL " + n); } }
  [STAThread] static int Main() { var w = new Window { Width = 400, Height = 300, Title = "test" }; var p = new StackPanel(); int clicks = 0; var b = new Button { Content = "Go" }; b.Click += delegate { clicks++; }; var t = new TextBox(); t.SetBinding(TextBox.TextProperty, new Binding("Name")); w.DataContext = new M { Name = "bound" };
    var x = (TextBlock)XamlReader.Parse("<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Text='from xaml' Foreground='Red'/>"); p.Children.Add(b); p.Children.Add(t); p.Children.Add(x); var l = new ListBox(); for (int i = 0; i < 50; i++) l.Items.Add(i); l.Height = 80; p.Children.Add(l); p.Background = Brushes.Yellow; w.Content = p;
    var a = new Application(); int n = 0; var m = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(500) }; m.Tick += delegate { if (++n == 1) { b.RaiseEvent(new RoutedEventArgs(Button.ClickEvent)); return; } m.Stop(); C("binding", t.Text == "bound"); C("xaml", x.Text == "from xaml" && x.ActualWidth > 0); C("layout", b.ActualWidth > 100);
      var r = new RenderTargetBitmap(300, 200, 96, 96, PixelFormats.Pbgra32); r.Render(p); var d = new byte[300 * 200 * 4]; r.CopyPixels(d, 1200, 0); int k = (190 * 300 + 5) * 4; C("drawn yellow", d[k] == 0 && d[k + 1] == 255 && d[k + 2] == 255); w.Close(); }; m.Start(); a.Run(w);
    C("click", clicks == 1); Console.WriteLine("wpf {0}: {1} checks, {2} failures", IntPtr.Size * 8, all, bad); return bad; } }
