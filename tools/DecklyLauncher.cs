// Deckly launcher: a small tray app that starts/stops the Deckly PC server
// (replaces start-server.bat / stop-server.bat). Build with tools\build-launcher.bat
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Management;
using System.Net;
using System.Net.NetworkInformation;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

static class Program
{
    [STAThread]
    static void Main()
    {
        bool created;
        using (Mutex m = new Mutex(true, "Deckly.Launcher.SingleInstance", out created))
        {
            if (!created)
            {
                // zaten açık: o pencereyi öne getir
                try { Native.AllowSetForegroundWindow(-1); Native.PostMessage((IntPtr)0xFFFF, Native.ShowMsg, IntPtr.Zero, IntPtr.Zero); } catch { }
                return;
            }
            try { Native.SetProcessDPIAware(); } catch { }  // yüksek çözünürlüklü ekranda bulanık olmasın
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
        }
    }
}

static class Loc
{
    static readonly bool tr = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "tr";
    public static string T(string turkish, string english) { return tr ? turkish : english; }
}

static class Native
{
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool AllowSetForegroundWindow(int pid);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, int m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int RegisterWindowMessage(string s);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] public static extern IntPtr LoadLibrary(string path);
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] public static extern IntPtr GetProcAddress(IntPtr h, string name);
    public static readonly int ShowMsg = RegisterWindowMessage("Deckly.Launcher.Show");
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr h, int attr, ref int val, int size);
    public static void DarkTitle(IntPtr h)  // koyu başlık çubuğu (Windows 10 2004 ve sonrası; eskisinde etkisiz)
    {
        int on = 1;
        try { DwmSetWindowAttribute(h, 20, ref on, 4); } catch { }
    }
}

// Renkler web paneliyle aynı
static class Ui
{
    public static readonly Color Bg = Color.FromArgb(0x14, 0x15, 0x19), Card = Color.FromArgb(0x1f, 0x20, 0x26), In = Color.FromArgb(0x28, 0x2a, 0x31),
        Line = Color.FromArgb(0x30, 0x32, 0x3a), Text = Color.FromArgb(0xec, 0xec, 0xf0), Mut = Color.FromArgb(0x9a, 0x9c, 0xa8),
        Accent = Color.FromArgb(0x5b, 0x8c, 0xff), Ok = Color.FromArgb(0x3e, 0xcf, 0x7a), Warn = Color.FromArgb(0xfa, 0xbe, 0x3c), Bad = Color.FromArgb(0xff, 0x7b, 0x7b);

    public static GraphicsPath Round(RectangleF r, float d)
    {
        GraphicsPath p = new GraphicsPath();
        p.AddArc(r.X, r.Y, d, d, 180, 90);
        p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }
    public static Color Mix(Color a, Color b, float t)
    {
        return Color.FromArgb((int)(a.R + (b.R - a.R) * t), (int)(a.G + (b.G - a.G) * t), (int)(a.B + (b.B - a.B) * t));
    }
}

// Yuvarlak köşeli düğme (Button'dan türer: klavye ve ekran okuyucu çalışmaya devam eder)
class RoundButton : Button
{
    public Color Fill = Ui.In, Border = Ui.Line, Ink = Ui.Text;
    public float Radius = 20f;
    bool hover, down;

    public RoundButton()
    {
        SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
        Cursor = Cursors.Hand;
    }
    protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { hover = down = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnMouseDown(MouseEventArgs e) { down = true; Invalidate(); base.OnMouseDown(e); }
    protected override void OnMouseUp(MouseEventArgs e) { down = false; Invalidate(); base.OnMouseUp(e); }
    protected override void OnPaint(PaintEventArgs e)
    {
        Graphics g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.Clear(Parent != null ? Parent.BackColor : Ui.Bg);
        Color f = Fill, b = Border, t = Ink;
        if (!Enabled) { f = Ui.Mix(f, Ui.Bg, 0.6f); b = Ui.Mix(b, Ui.Bg, 0.5f); t = Ui.Mix(t, Ui.Bg, 0.6f); }
        else if (down) f = Ui.Mix(f, Color.Black, 0.18f);
        else if (hover) f = Ui.Mix(f, Color.White, 0.09f);
        RectangleF r = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f);
        using (GraphicsPath p = Ui.Round(r, Radius))
        using (SolidBrush br = new SolidBrush(f))
        using (Pen pen = new Pen(Focused && ShowFocusCues ? Ui.Text : b))
        {
            g.FillPath(br, p);
            g.DrawPath(pen, p);
        }
        TextRenderer.DrawText(g, Text, Font, ClientRectangle, t, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
    }
}

// ---------------------------------------------------------------- WebView2 (Windows'un Edge tabanlı web bileşeni)
// Gereken arabirimlerin baş kısımları; ek DLL dağıtmadan, bilgisayarda kurulu bileşene doğrudan bağlanılır.
// Yöntemlerin sırası önemlidir (COM tablosu), kullanılmayanlar yer tutucudur.
[ComImport, Guid("4E8A3389-C9D8-4BD2-B6B5-124FEE6CC14D"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvEnvironmentDone { [PreserveSig] int Invoke(int hr, IWvEnvironment env); }
[ComImport, Guid("6C4819F3-C9B7-4260-8127-C9F5BDE7F68C"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvControllerDone { [PreserveSig] int Invoke(int hr, IWvController c); }
[ComImport, Guid("D33A35BF-1C49-4F98-93AB-006E0533FE1C"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvNavigated { [PreserveSig] int Invoke(IntPtr sender, IWvNavigatedArgs a); }
[ComImport, Guid("79E0AEA4-990B-42D9-AA1D-0FCC2E5BC7F1"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvProcessFailed { [PreserveSig] int Invoke(IntPtr sender, IntPtr args); }
[ComImport, Guid("30D68B7D-20D9-4752-A9CA-EC8448FBB5C1"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvNavigatedArgs { int GetIsSuccess(); }
[ComImport, Guid("B96D755E-0319-4E92-A296-23436F46A1FC"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvEnvironment { void CreateController(IntPtr parent, IWvControllerDone done); }

[StructLayout(LayoutKind.Sequential)]
struct WvRect { public int L, T, R, B; }

[ComImport, Guid("4D00C0D1-9434-4EB6-8078-8697A560334F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvController
{
    int GetIsVisible(); void SetIsVisible(int v);
    WvRect GetBounds(); void SetBounds(WvRect r);
    double GetZoom(); void SetZoom(double z);
    void _1(); void _2(); void _3();
    void MoveFocus(int reason);
    void _4(); void _5(); void _6(); void _7(); void _8(); void _9(); void _10(); void _11(); void _12(); void _13();
    void NotifyMoved();
    void Close();
    IWvCore GetCore();
}
[ComImport, Guid("76ECEACB-0462-4D94-AC83-423A6793775E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvCore
{
    IWvSettings GetSettings();
    void _1();
    void Navigate([MarshalAs(UnmanagedType.LPWStr)] string url);
    void _2(); void _3(); void _4(); void _5(); void _6(); void _7(); void _8(); void _9(); void _10();
    long AddNavigationCompleted(IWvNavigated h);
    void _11(); void _12(); void _13(); void _14(); void _15(); void _16(); void _17(); void _18(); void _19();
    long AddProcessFailed(IWvProcessFailed h);
}
[ComImport, Guid("E562E4F0-D7FA-43AC-8D71-C05150499F00"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IWvSettings
{
    void _1(); void _2(); void _3(); void _4(); void _5(); void _6(); void _7();
    void SetStatusBar(int on);
}

// Paneli bir denetimin içinde gösterir. Pencere gizlenince kapatılır: tepside dururken bellek harcamaz.
class WebPanel
{
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    delegate int CreateEnv([MarshalAs(UnmanagedType.U1)] bool checkRunning, int runtimeType, [MarshalAs(UnmanagedType.LPWStr)] string dataDir, IntPtr options, IWvEnvironmentDone done);

    readonly Control host;
    readonly MethodInvoker changed;
    IWvController ctl;
    IWvCore core;
    int gen;         // kapatılınca eski, geç gelen yanıtlar yok sayılır
    DateTime opened;
    public bool Ready, Failed;
    public string Error = "";
    public bool Open { get; private set; }

    public WebPanel(Control host, MethodInvoker changed)
    {
        this.host = host;
        this.changed = changed;
        host.Resize += delegate { Fit(); };
    }

    // Bileşenin dosyası: kayıt defterindeki sürüm ve konumdan bulunur
    static string RuntimeDll()
    {
        const string key = @"Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
        foreach (string root in new string[] { @"HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\", @"HKEY_LOCAL_MACHINE\SOFTWARE\", @"HKEY_CURRENT_USER\SOFTWARE\" })
        {
            string ver = Registry.GetValue(root + key, "pv", null) as string, loc = Registry.GetValue(root + key, "location", null) as string;
            if (string.IsNullOrEmpty(ver) || string.IsNullOrEmpty(loc)) continue;
            string f = Path.Combine(loc, ver, "EBWebView", IntPtr.Size == 8 ? "x64" : "x86", "EmbeddedBrowserWebView.dll");
            if (File.Exists(f)) return f;
        }
        return null;
    }

    public void Show(string url)
    {
        if (Open || Failed) return;
        Open = true;
        opened = DateTime.UtcNow;
        int my = ++gen;
        try
        {
            string dll = RuntimeDll();
            if (dll == null) throw new Exception("WebView2 kurulu değil");
            IntPtr h = Native.LoadLibrary(dll);
            IntPtr fn = h == IntPtr.Zero ? IntPtr.Zero : Native.GetProcAddress(h, "CreateWebViewEnvironmentWithOptionsInternal");
            if (fn == IntPtr.Zero) throw new Exception("WebView2 yüklenemedi");
            // ilk karede beyaz parlama olmasın
            Environment.SetEnvironmentVariable("WEBVIEW2_DEFAULT_BACKGROUND_COLOR", "0xFF141519");
            string data = Environment.GetEnvironmentVariable("WEBVIEW2_USER_DATA_FOLDER");
            if (string.IsNullOrEmpty(data))
                data = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Deckly", "WebView2");
            Directory.CreateDirectory(data);
            CreateEnv create = (CreateEnv)Marshal.GetDelegateForFunctionPointer(fn, typeof(CreateEnv));
            int hr = create(true, 0, data, IntPtr.Zero, new EnvDone(this, my, url));
            if (hr < 0) Marshal.ThrowExceptionForHR(hr);
        }
        catch (Exception ex) { Fail(my, ex.Message); }
    }

    public void CheckTimeout() { if (Open && !Ready && (DateTime.UtcNow - opened).TotalSeconds > 20) Fail(gen, "zaman aşımı"); }

    void Fail(int my, string why)
    {
        if (my != gen) return;
        Close();
        Failed = true;
        Error = why;
        changed();
    }

    public void Close()
    {
        gen++;
        Open = Ready = false;
        IWvController c = ctl;
        ctl = null;
        core = null;
        if (c != null) try { c.Close(); } catch { }
    }

    public void Fit()
    {
        if (ctl == null) return;
        WvRect r = new WvRect();
        r.R = host.ClientSize.Width;
        r.B = host.ClientSize.Height;
        try { ctl.SetBounds(r); ctl.SetIsVisible(Ready && host.Width > 0 && host.Height > 0 ? 1 : 0); } catch { }
    }
    public void Moved() { if (ctl != null) try { ctl.NotifyMoved(); } catch { } }
    public void Focus() { if (ctl != null && Ready) try { ctl.MoveFocus(0); } catch { } }

    void GotController(int my, IWvController c, string url)
    {
        if (my != gen) { try { c.Close(); } catch { } return; }
        ctl = c;
        core = c.GetCore();
        try { core.GetSettings().SetStatusBar(0); } catch { }
        core.AddNavigationCompleted(new Navigated(this, my));
        core.AddProcessFailed(new Crashed(this, my));
        Fit();
        core.Navigate(url);
    }

    class EnvDone : IWvEnvironmentDone
    {
        readonly WebPanel p; readonly int my; readonly string url;
        public EnvDone(WebPanel p, int my, string url) { this.p = p; this.my = my; this.url = url; }
        public int Invoke(int hr, IWvEnvironment env)
        {
            if (my != p.gen) return 0;
            try
            {
                if (hr < 0 || env == null) throw new Exception("WebView2 0x" + hr.ToString("X8"));
                env.CreateController(p.host.Handle, new CtlDone(p, my, url));
            }
            catch (Exception ex) { p.Fail(my, ex.Message); }
            return 0;
        }
    }
    class CtlDone : IWvControllerDone
    {
        readonly WebPanel p; readonly int my; readonly string url;
        public CtlDone(WebPanel p, int my, string url) { this.p = p; this.my = my; this.url = url; }
        public int Invoke(int hr, IWvController c)
        {
            try
            {
                if (hr < 0 || c == null) throw new Exception("WebView2 0x" + hr.ToString("X8"));
                p.GotController(my, c, url);
            }
            catch (Exception ex) { p.Fail(my, ex.Message); }
            return 0;
        }
    }
    class Navigated : IWvNavigated
    {
        readonly WebPanel p; readonly int my;
        public Navigated(WebPanel p, int my) { this.p = p; this.my = my; }
        public int Invoke(IntPtr sender, IWvNavigatedArgs a)
        {
            if (my != p.gen) return 0;
            bool ok = false;
            try { ok = a.GetIsSuccess() != 0; } catch { }
            if (ok) p.Ready = true;
            else p.Close();   // sunucu o anda kapandı: durum yenilenince yeniden denenir
            p.host.BeginInvoke(p.changed);
            return 0;
        }
    }
    class Crashed : IWvProcessFailed
    {
        readonly WebPanel p; readonly int my;
        public Crashed(WebPanel p, int my) { this.p = p; this.my = my; }
        public int Invoke(IntPtr sender, IntPtr args)
        {
            if (my == p.gen) p.host.BeginInvoke((MethodInvoker)delegate { if (my == p.gen) { p.Close(); p.changed(); } });
            return 0;
        }
    }
}

// Çizimi titremeyen düz yüzey
class Surface : Panel
{
    public Surface() { DoubleBuffered = true; ResizeRedraw = true; }
}

class MainForm : Form
{
    readonly string root;
    readonly string serverDir;
    readonly int webPort;
    readonly float k;  // ekran ölçeği (1 = %100)
    readonly Label status = new Label(), hint = new Label(), swVal = new Label(), pcVal = new Label();
    readonly RoundButton btnMain = new RoundButton(), btnPanel = new RoundButton(), btnStop = new RoundButton(), btnBrowser = new RoundButton();
    readonly Surface home = new Surface(), bar = new Surface();  // home: sunucu kapalıyken; bar: panelin altındaki şerit
    readonly Panel webHost = new Panel();
    readonly Label barText = new Label();
    readonly WebPanel web;
    readonly NotifyIcon tray = new NotifyIcon();
    readonly ToolStripMenuItem miStart, miStop, miPanel;
    readonly AutoResetEvent poke = new AutoResetEvent(false);
    readonly Bitmap logo;
    Color dotColor = Ui.Mut;
    volatile bool busy, closed;
    volatile string busyText = "";
    bool reallyExit;
    // arka plan yoklamasının son sonucu
    volatile bool up, any;
    volatile string switchIp = "", pcIp = "";

    int S(float v) { return (int)Math.Round(v * k); }

    public MainForm()
    {
        root = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
        serverDir = Path.Combine(root, "server");
        string p = Environment.GetEnvironmentVariable("SD_WEB_PORT");
        int pp;
        webPort = (p != null && int.TryParse(p, out pp)) ? pp : 8765;
        using (Graphics g = Graphics.FromHwnd(IntPtr.Zero)) k = g.DpiX / 96f;

        Text = "Deckly";
        AutoScaleMode = AutoScaleMode.None;  // ölçek S() ile verilir
        StartPosition = FormStartPosition.CenterScreen;
        Rectangle area = Screen.PrimaryScreen.WorkingArea;
        ClientSize = new Size(Math.Min(S(1240), area.Width - S(60)), Math.Min(S(820), area.Height - S(80)));
        MinimumSize = new Size(Math.Min(S(720), area.Width), Math.Min(S(560), area.Height));
        home.Size = new Size(S(400), S(404));
        home.BackColor = webHost.BackColor = Ui.Bg;
        home.Paint += PaintHome;
        Controls.Add(home);
        // alt şerit: durum + Tarayıcıda aç + Durdur
        bar.BackColor = Color.FromArgb(0x19, 0x1a, 0x1f);
        bar.Dock = DockStyle.Bottom;
        bar.Height = S(46);
        bar.Visible = webHost.Visible = false;
        bar.Paint += PaintBar;
        webHost.Dock = DockStyle.Fill;
        Controls.Add(webHost);
        Controls.Add(bar);
        web = new WebPanel(webHost, ShowState);
        DoubleBuffered = true;
        BackColor = Ui.Bg;
        ForeColor = Ui.Text;
        Font = new Font("Segoe UI", 9.75f);
        Icon appIcon = null;
        try { appIcon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
        if (appIcon != null) Icon = appIcon;
        try { using (Stream st = typeof(MainForm).Assembly.GetManifestResourceStream("logo")) logo = new Bitmap(st); }  // icon.jpg exe'ye gömülüdür
        catch { if (appIcon != null) logo = appIcon.ToBitmap(); }

        // durum kartı
        Put(status, 58, 98, 306, 28, 13f, "Segoe UI Semibold", Ui.Text, Ui.Card, ContentAlignment.MiddleLeft);
        Put(hint, 60, 126, 304, 40, 9.5f, "Segoe UI", Ui.Mut, Ui.Card, ContentAlignment.TopLeft);
        // bilgi satırları
        Label l1 = new Label(), l2 = new Label();
        l1.Text = "Switch";
        l2.Text = Loc.T("Bu bilgisayar", "This PC");
        Put(l1, 38, 196, 120, 30, 9.75f, "Segoe UI", Ui.Mut, Ui.Card, ContentAlignment.MiddleLeft);
        Put(l2, 38, 236, 120, 30, 9.75f, "Segoe UI", Ui.Mut, Ui.Card, ContentAlignment.MiddleLeft);
        Put(swVal, 158, 196, 204, 30, 9.75f, "Segoe UI", Ui.Text, Ui.Card, ContentAlignment.MiddleRight);
        Put(pcVal, 158, 236, 204, 30, 9.75f, "Segoe UI", Ui.Text, Ui.Card, ContentAlignment.MiddleRight);

        btnPanel.Text = Loc.T("Paneli aç", "Open panel");
        foreach (RoundButton b in new RoundButton[] { btnPanel, btnMain })
        {
            b.Font = new Font("Segoe UI Semibold", 10.5f);
            b.Radius = 20f * k;
            home.Controls.Add(b);
        }
        btnPanel.SetBounds(S(20), S(292), S(174), S(44));
        btnMain.SetBounds(S(206), S(292), S(174), S(44));
        btnBrowser.Text = Loc.T("Tarayıcıda aç", "Open in browser");
        btnStop.Text = Loc.T("Durdur", "Stop");
        foreach (RoundButton b in new RoundButton[] { btnBrowser, btnStop })
        {
            b.Font = new Font("Segoe UI", 9f);
            b.Radius = 14f * k;
            b.Size = new Size(b == btnStop ? S(86) : S(124), S(30));
            bar.Controls.Add(b);
        }
        barText.Font = new Font("Segoe UI", 9f);
        barText.ForeColor = Ui.Mut;
        barText.AutoEllipsis = true;
        barText.TextAlign = ContentAlignment.MiddleLeft;
        bar.Controls.Add(barText);
        bar.Resize += delegate { LayoutBar(); };
        btnBrowser.Click += delegate { OpenBrowser(); };
        btnStop.Click += delegate { StopServer(); };
        btnPanel.Click += delegate { OpenBrowser(); };
        btnMain.Click += delegate { if (any) StopServer(); else StartServer(); };
        Label foot = new Label();
        foot.Text = Loc.T("Pencereyi kapatınca arka planda çalışmaya devam eder. Tamamen kapatmak için tepsi simgesine sağ tıklayın.",
                          "Closing this window keeps it running. To quit, right-click the icon in the system tray.");
        Put(foot, 24, 350, 352, 40, 8.25f, "Segoe UI", Ui.Mut, Ui.Bg, ContentAlignment.TopCenter);

        ContextMenuStrip menu = new ContextMenuStrip();
        miPanel = new ToolStripMenuItem(Loc.T("Paneli aç", "Open panel"), null, delegate { OpenPanel(); });
        miStart = new ToolStripMenuItem(Loc.T("Sunucuyu başlat", "Start server"), null, delegate { StartServer(); });
        miStop = new ToolStripMenuItem(Loc.T("Sunucuyu durdur", "Stop server"), null, delegate { StopServer(); });
        menu.Items.Add(miPanel);
        menu.Items.Add(Loc.T("Pencereyi göster", "Show window"), null, delegate { ShowWindow(); });
        menu.Items.Add("-");
        menu.Items.Add(miStart);
        menu.Items.Add(miStop);
        menu.Items.Add("-");
        menu.Items.Add(Loc.T("Çık (sunucuyu durdurur)", "Quit (stops the server)"), null, delegate { QuitAll(); });
        tray.ContextMenuStrip = menu;
        tray.Icon = appIcon ?? SystemIcons.Application;
        tray.Text = "Deckly";
        tray.Visible = true;
        tray.DoubleClick += delegate { ShowWindow(); };

        CenterHome();
        LayoutBar();
        Resize += delegate { CenterHome(); };
        Move += delegate { web.Moved(); };
        Activated += delegate { web.Focus(); };
        ShowState();
        Load += delegate
        {
            Thread t = new Thread(PollLoop);
            t.IsBackground = true;
            t.Start();
            StartServer();
        };
        FormClosing += OnClosing;
    }

    void Put(Label l, float x, float y, float w, float h, float pt, string font, Color ink, Color back, ContentAlignment al)
    {
        l.SetBounds(S(x), S(y), S(w), S(h));
        l.Font = new Font(font, pt);
        l.ForeColor = ink;
        l.BackColor = back;
        l.TextAlign = al;
        l.AutoEllipsis = true;
        home.Controls.Add(l);
    }

    protected override void OnHandleCreated(EventArgs e) { base.OnHandleCreated(e); Native.DarkTitle(Handle); }

    void CenterHome() { home.Location = new Point((ClientSize.Width - home.Width) / 2, Math.Max(0, (ClientSize.Height - home.Height) / 2)); }

    void LayoutBar()
    {
        int y = (bar.Height - btnStop.Height) / 2;
        btnStop.Location = new Point(bar.Width - btnStop.Width - S(12), y);
        btnBrowser.Location = new Point(btnStop.Left - btnBrowser.Width - S(8), y);
        barText.SetBounds(S(34), 2, Math.Max(0, btnBrowser.Left - S(44)), bar.Height - 3);
    }

    void PaintBar(object sender, PaintEventArgs e)
    {
        Graphics g = e.Graphics;
        using (Pen line = new Pen(Ui.Line)) g.DrawLine(line, 0, 0, bar.Width, 0);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        using (SolidBrush d = new SolidBrush(dotColor)) g.FillEllipse(d, S(18), (bar.Height - S(8)) / 2f, S(8), S(8));
    }

    // Deckly ikinci kez açılınca gelen ileti: pencere öne gelir
    protected override void WndProc(ref Message m)
    {
        if (m.Msg == Native.ShowMsg && !closed) ShowWindow();
        base.WndProc(ref m);
    }

    void PaintHome(object sender, PaintEventArgs e)
    {
        Graphics g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
        if (logo != null)
        {
            RectangleF lr = new RectangleF(S(20), S(18), S(44), S(44));
            using (Bitmap sm = new Bitmap((int)lr.Width, (int)lr.Height))
            {
                using (Graphics sg = Graphics.FromImage(sm))
                {
                    sg.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    sg.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    sg.DrawImage(logo, 0, 0, sm.Width, sm.Height);
                }
                using (TextureBrush tb = new TextureBrush(sm))
                using (GraphicsPath p = Ui.Round(lr, 22f * k))
                {
                    tb.TranslateTransform(lr.X, lr.Y);
                    g.FillPath(tb, p);
                }
            }
        }
        using (Font f1 = new Font("Segoe UI Semibold", 15f))
            TextRenderer.DrawText(g, "Deckly", f1, new Rectangle(S(74), S(18), S(300), S(44)), Ui.Text, TextFormatFlags.VerticalCenter | TextFormatFlags.NoPadding);
        using (SolidBrush card = new SolidBrush(Ui.Card))
        using (Pen line = new Pen(Ui.Line))
        {
            foreach (RectangleF r in new RectangleF[] { new RectangleF(S(20), S(80), S(360), S(92)), new RectangleF(S(20), S(186), S(360), S(90)) })
                using (GraphicsPath p = Ui.Round(r, 28f * k)) { g.FillPath(card, p); g.DrawPath(line, p); }
            g.DrawLine(line, S(38), S(231), S(362), S(231));
        }
        using (SolidBrush halo = new SolidBrush(Color.FromArgb(50, dotColor))) g.FillEllipse(halo, S(34), S(105), S(16), S(16));
        using (SolidBrush d = new SolidBrush(dotColor)) g.FillEllipse(d, S(38), S(109), S(8), S(8));
    }

    void OnClosing(object s, FormClosingEventArgs e)
    {
        if (!reallyExit && e.CloseReason == CloseReason.UserClosing)
        {
            e.Cancel = true;  // X: tepsiye küçül, sunucu çalışmaya devam eder
            Hide();
            web.Close();
            tray.ShowBalloonTip(2500, "Deckly", Loc.T("Arka planda çalışıyor. Simgeye sağ tıklayın.", "Running in the background. Right-click the icon."), ToolTipIcon.Info);
        }
    }

    void ShowWindow()
    {
        Show();
        if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
        Activate();
        ShowState();
    }

    void QuitAll()
    {
        reallyExit = true;
        closed = true;
        tray.Visible = false;
        Hide();
        web.Close();
        StopServerNow();
        Application.Exit();
    }

    // ---------------------------------------------------------------- sunucu
    bool PortListening()
    {
        try
        {
            foreach (var ep in IPGlobalProperties.GetIPGlobalProperties().GetActiveTcpListeners())
                if (ep.Port == webPort) return true;
        }
        catch { }
        return false;
    }

    // Panel portunu dinleyen python islemi (eski surumden ya da bat'tan acilmis olsa da bulunur)
    int ListenerPid()
    {
        try
        {
            ProcessStartInfo psi = new ProcessStartInfo("netstat", "-ano -p TCP");
            psi.CreateNoWindow = true;
            psi.UseShellExecute = false;
            psi.RedirectStandardOutput = true;
            using (Process p = Process.Start(psi))
            {
                string o = p.StandardOutput.ReadToEnd();
                p.WaitForExit(5000);
                foreach (string line in o.Split('\n'))
                {
                    string[] f = line.Split(new char[] { ' ', '\t', '\r' }, StringSplitOptions.RemoveEmptyEntries);
                    if (f.Length >= 5 && f[3] == "LISTENING" && (f[1].EndsWith(":" + webPort)))
                    {
                        int pid;
                        if (int.TryParse(f[4], out pid))
                        {
                            try
                            {
                                string n = Process.GetProcessById(pid).ProcessName.ToLowerInvariant();
                                if (n == "python" || n == "pythonw" || n == "py") return pid;
                            }
                            catch { }
                        }
                    }
                }
            }
        }
        catch { }
        return 0;
    }

    List<int> ServerPids()
    {
        List<int> ids = new List<int>();
        int lp = ListenerPid();
        if (lp != 0) ids.Add(lp);
        try
        {
            string logPath = Path.Combine(serverDir, "deckly-server.log");
            using (ManagementObjectSearcher s = new ManagementObjectSearcher("SELECT ProcessId, Name, CommandLine FROM Win32_Process WHERE Name = 'cmd.exe'"))
            foreach (ManagementObject o in s.Get())
            {
                string cmd = (o["CommandLine"] as string) ?? "";
                if (cmd.IndexOf(logPath, StringComparison.OrdinalIgnoreCase) >= 0) ids.Add(Convert.ToInt32(o["ProcessId"]));
            }
        }
        catch { }
        return ids;
    }
    bool ServerRunning() { return ServerPids().Count > 0; }

    // Yoklama arka planda yapılır: pencere hiç takılmaz
    void PollLoop()
    {
        while (!closed)
        {
            bool u = PortListening();
            bool a = u || (!busy && ServerRunning());
            string sw = "", pc = "";
            if (u) ReadServerStatus(out sw, out pc);
            up = u; any = a; switchIp = sw; pcIp = pc;
            Ui_(ShowState);
            poke.WaitOne(1500);
        }
    }
    void Ui_(MethodInvoker f) { try { if (!closed && IsHandleCreated) BeginInvoke(f); } catch (InvalidOperationException) { } }

    // Sunucunun /api/status yanıtı: bağlı Switch'in adresi ve bu bilgisayarın adresi
    void ReadServerStatus(out string sw, out string pc)
    {
        sw = pc = "";
        try
        {
            HttpWebRequest rq = (HttpWebRequest)WebRequest.Create("http://127.0.0.1:" + webPort + "/api/status");
            rq.Proxy = null;
            rq.Timeout = rq.ReadWriteTimeout = 1500;
            using (WebResponse rs = rq.GetResponse())
            using (StreamReader r = new StreamReader(rs.GetResponseStream(), Encoding.UTF8))
            {
                string j = r.ReadToEnd();
                sw = Regex.Match(j, "\"switch\"\\s*:\\s*\"([0-9.]*)\"").Groups[1].Value;
                pc = Regex.Match(j, "\"ips\"\\s*:\\s*\\[\\s*\"([0-9.]+)\"").Groups[1].Value;
            }
        }
        catch { }
    }

    static void Emphasize(RoundButton b, bool on)
    {
        b.Fill = on ? Ui.Accent : Ui.In;
        b.Border = on ? Ui.Accent : Ui.Line;
        b.Ink = on ? Color.FromArgb(0x0b, 0x10, 0x20) : Ui.Text;
        b.Invalidate();
    }

    void ShowState()
    {
        Color c;
        string st, h = "";
        if (busy) { c = Ui.Warn; st = busyText; }
        else if (up)
        {
            c = Ui.Ok;
            st = Loc.T("Sunucu çalışıyor", "Server is running");
            h = switchIp != "" ? Loc.T("Her şey hazır.", "Everything is ready.")
                               : Loc.T("Switch'te Deckly'yi açın, bu bilgisayarı kendisi bulur.", "Open Deckly on the Switch; it finds this PC by itself.");
        }
        else if (any) { c = Ui.Warn; st = Loc.T("Sunucu başlıyor…", "Server is starting…"); }
        else
        {
            c = Ui.Bad;
            st = Loc.T("Sunucu kapalı", "Server is off");
            h = Loc.T("Kullanmak için Başlat'a basın.", "Press Start to use Deckly.");
        }
        if (busy && st.Length > 34)  // uzun ileti (ilk kurulum): iki satıra böl
        {
            h = Loc.T("Yalnızca ilk açılışta olur, birkaç dakika sürebilir.", "First run only, this may take a few minutes.");
            st = Loc.T("Gerekli paketler kuruluyor…", "Installing requirements…");
        }
        if (c != dotColor) { dotColor = c; home.Invalidate(); bar.Invalidate(); }
        status.Text = st;
        hint.Text = h;
        bool on = up && !busy;
        swVal.Text = on && switchIp != "" ? Loc.T("Bağlı", "Connected") + "  \u00B7  " + switchIp : on ? Loc.T("Bekleniyor", "Waiting") : "\u2014";
        swVal.ForeColor = on && switchIp != "" ? Ui.Ok : Ui.Mut;
        pcVal.Text = on && pcIp != "" ? pcIp : "\u2014";
        btnMain.Text = any ? Loc.T("Durdur", "Stop") : Loc.T("Başlat", "Start");
        btnMain.Enabled = !busy;
        btnPanel.Text = web.Failed ? Loc.T("Tarayıcıda aç", "Open in browser") : Loc.T("Panel açılıyor…", "Opening panel…");
        btnPanel.Visible = on;  // sunucu kapalıyken tek düğme: Başlat
        btnMain.SetBounds(on ? S(206) : S(20), S(292), on ? S(174) : S(360), S(44));
        btnPanel.Enabled = on && web.Failed;
        Emphasize(btnPanel, any || busy);  // öne çıkan düğme: o an sıradaki iş
        Emphasize(btnMain, !any && !busy);
        miPanel.Enabled = on;

        // Panel: sunucu açık ve pencere görünürken içeride durur; aksi halde kapatılır
        barText.Text = Loc.T("Sunucu çalışıyor", "Server is running") + (pcIp != "" ? "   \u00B7   " + Loc.T("Bu bilgisayar: ", "This PC: ") + pcIp : "");
        if (on && Visible) { web.Show("http://127.0.0.1:" + webPort + "/"); web.CheckTimeout(); }
        else if (web.Open) web.Close();
        bool inside = on && web.Ready;
        if (webHost.Visible != inside || home.Visible == inside)
        {
            webHost.Visible = bar.Visible = inside;
            home.Visible = !inside;
            web.Fit();
            if (inside && ContainsFocus) web.Focus();
        }
        miStart.Enabled = !busy && !any;
        miStop.Enabled = !busy && any;
        tray.Text = "Deckly - " + (up ? Loc.T("çalışıyor", "running") : Loc.T("kapalı", "off"));
    }

    void OpenPanel() { if (web.Failed) OpenBrowser(); else ShowWindow(); }

    void OpenBrowser()
    {
        try { Process.Start("http://localhost:" + webPort); } catch { }
    }

    string[] FindPython()
    {
        string[][] cands = new string[][] { new string[] { "py", "-3" }, new string[] { "python" } };
        foreach (string[] c in cands)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(c[0], (c.Length > 1 ? c[1] + " " : "") + "--version");
                psi.CreateNoWindow = true;
                psi.UseShellExecute = false;
                psi.RedirectStandardOutput = true;
                psi.RedirectStandardError = true;
                using (Process p = Process.Start(psi))
                {
                    p.WaitForExit(8000);
                    if (p.HasExited && p.ExitCode == 0) return c;
                }
            }
            catch { }
        }
        return null;
    }

    void StartServer()
    {
        if (busy) return;
        busy = true;
        busyText = Loc.T("Sunucu başlatılıyor…", "Starting the server…");
        ShowState();
        ThreadPool.QueueUserWorkItem(delegate { DoStart(); });
    }

    void DoStart()
    {
        string error = null;
        try
        {
            bool already = ServerRunning();  // başka yerden açılmış olabilir
            string[] py = already ? null : FindPython();
            if (already) { }
            else if (py == null)
            {
                error = Loc.T("Python 3.10 veya yenisi bulunamadı. python.org'dan kurun ve kurulumda \"Add python.exe to PATH\" kutusunu işaretleyin.",
                              "Python 3.10 or newer was not found. Install it from python.org and tick \"Add python.exe to PATH\".");
            }
            else
            {
                string pyCmd = py[0] + (py.Length > 1 ? " " + py[1] : "");
                string marker = Path.Combine(serverDir, ".deps_ok");
                if (!File.Exists(marker))
                {
                    busyText = Loc.T("Gerekli paketler kuruluyor (ilk açılışta, birkaç dakika sürebilir)…", "Installing requirements (first run only, may take a few minutes)…");
                    Ui_(ShowState);
                    ProcessStartInfo pip = new ProcessStartInfo(py[0], (py.Length > 1 ? py[1] + " " : "") + "-m pip install -r requirements.txt");
                    pip.WorkingDirectory = serverDir;
                    pip.CreateNoWindow = true;
                    pip.UseShellExecute = false;
                    pip.RedirectStandardOutput = true;
                    pip.RedirectStandardError = true;
                    using (Process p = Process.Start(pip))
                    {
                        string o = p.StandardOutput.ReadToEnd() + p.StandardError.ReadToEnd();
                        p.WaitForExit();
                        if (p.ExitCode != 0) error = Loc.T("Paketler kurulamadı:\n", "Installing the requirements failed:\n") + Tail(o, 600);
                        else File.WriteAllText(marker, "ok");
                    }
                }
                if (error == null)
                {
                    busyText = Loc.T("Sunucu başlatılıyor…", "Starting the server…");
                    Ui_(ShowState);
                    string log = Path.Combine(serverDir, "deckly-server.log");
                    ProcessStartInfo psi = new ProcessStartInfo("cmd.exe", "/c \"" + pyCmd + " -X utf8 server.py > \"" + log + "\" 2>&1\"");
                    psi.WorkingDirectory = serverDir;
                    psi.CreateNoWindow = true;
                    psi.UseShellExecute = false;
                    psi.EnvironmentVariables["PYTHONIOENCODING"] = "utf-8";
                    Process.Start(psi);
                    for (int i = 0; i < 60 && !PortListening(); i++)
                    {
                        Thread.Sleep(500);
                        if (ServerPids().Count == 0 && i > 6) break;
                    }
                    if (!PortListening())
                        error = Loc.T("Sunucu açılamadı. Ayrıntı için şu dosyaya bakın:\n", "The server did not start. See the log:\n") + log + "\n\n" + Tail(ReadLog(log), 500);
                }
            }
        }
        catch (Exception ex) { error = ex.Message; }
        up = PortListening();
        any = up;
        busy = false;
        Ui_(ShowState);
        poke.Set();
        if (error != null) Ui_(delegate { MessageBox.Show(this, error, "Deckly", MessageBoxButtons.OK, MessageBoxIcon.Warning); });
    }

    static string ReadLog(string path)
    {
        try { using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite)) using (StreamReader r = new StreamReader(fs, Encoding.UTF8)) return r.ReadToEnd(); }
        catch { return ""; }
    }

    static string Tail(string s, int n) { return s.Length <= n ? s : s.Substring(s.Length - n); }

    void StopServer()
    {
        if (busy) return;
        busy = true;
        busyText = Loc.T("Sunucu durduruluyor…", "Stopping the server…");
        ShowState();
        ThreadPool.QueueUserWorkItem(delegate
        {
            StopServerNow();
            up = PortListening();
            any = up;
            busy = false;
            Ui_(ShowState);
            poke.Set();
        });
    }

    void StopServerNow()
    {
        for (int round = 0; round < 3; round++)
        {
            List<int> ids = ServerPids();
            if (ids.Count == 0) break;
            foreach (int id in ids)
            {
                try
                {
                    ProcessStartInfo psi = new ProcessStartInfo("taskkill", "/PID " + id + " /T /F");
                    psi.CreateNoWindow = true;
                    psi.UseShellExecute = false;
                    psi.RedirectStandardOutput = true;
                    psi.RedirectStandardError = true;
                    using (Process p = Process.Start(psi)) { p.StandardOutput.ReadToEnd(); p.WaitForExit(5000); }
                }
                catch { }
            }
            Thread.Sleep(400);
        }
    }
}
