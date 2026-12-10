// Fallout 4 Online launcher: the loading screen (GPL-3.0). Plain C# 5, as Launcher.cs.
//
// From the desktop shortcut the player sees this screen, not Fallout 4's main menu: the logo's intro, then what is
// happening (Steam, the game starting, the character loading, the server) until the plugin says the character stands in
// the world. The plugin writes how far it is to Documents\My Games\Fallout4\F4SE\F4Online-launch.txt (AltStart.cpp,
// LaunchState); this screen reads it. It covers the whole screen and stays on top of the game while the game loads, but
// never takes the keyboard from it (WS_EX_NOACTIVATE), so the game is in front the moment the screen fades.
using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Windows.Forms;

namespace Fallout4Online
{
	class Splash : Form
	{
		public static string StateFile
		{
			get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), @"My Games\Fallout4\F4SE\F4Online-launch.txt"); }
		}

		static readonly string[] STEPS = { "Checking for updates", "Starting Steam", "Starting Fallout 4", "Loading your character", "Joining the server" };
		static readonly string[] TIPS = {
			"There is no fast travel on the server: the Commonwealth is walked, together.",
			"Go down in a fight and a friend can revive you with a stimpak.",
			"Press F1 in the game for the Fallout 4 Online menu.",
			"Type !help in the chat for the server's commands.",
			"Loot is shared: near a body, players take turns.",
			"F11 is photo mode.",
		};

		readonly Stopwatch clock = Stopwatch.StartNew();
		readonly Timer frame = new Timer { Interval = 16 };
		string status = "", detail = "";
		int step;
		bool fading;
		Action fadeDone;

		public Splash()
		{
			Text = "Fallout 4 Online";
			try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
			FormBorderStyle = FormBorderStyle.None;
			StartPosition = FormStartPosition.Manual;
			Bounds = Screen.PrimaryScreen.Bounds;
			BackColor = Logo.INK;
			DoubleBuffered = true;
			SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint, true);
			frame.Tick += delegate {
				if (fading) {
					Opacity = Math.Max(0, Opacity - 0.06);
					if (Opacity <= 0) { frame.Stop(); Hide(); var done = fadeDone; fadeDone = null; if (done != null) done(); }
				}
				Invalidate();
			};
			frame.Start();
			Click += delegate { if (CanHide) Finish(null); };
			Cursor = Cursors.WaitCursor;
		}

		// Never activated: the game keeps the keyboard and mouse while this is on top of it.
		protected override bool ShowWithoutActivation { get { return true; } }
		protected override CreateParams CreateParams
		{
			get { var p = base.CreateParams; p.ExStyle |= 0x08000000; return p; }  // WS_EX_NOACTIVATE
		}

		// Shown long enough that something may be wrong: a click hides the screen (the game goes on behind it).
		bool CanHide { get { return clock.Elapsed.TotalSeconds > 45; } }

		public void SetStep(int a_step, string a_status, string a_detail)
		{
			step = a_step;
			status = a_status ?? STEPS[Math.Min(a_step, STEPS.Length - 1)];
			detail = a_detail ?? "";
		}

		// On top of everything once the game is starting (before that, Steam's sign-in must be reachable).
		public void Cover(bool a_on) { TopMost = a_on; }

		// Fades out, then a_then.
		public void Finish(Action a_then)
		{
			if (fading) return;
			Program.Log("loading screen: done (" + status + ")");
			fadeDone = a_then;
			fading = true;
		}

		protected override void OnPaint(PaintEventArgs e)
		{
			Render(e.Graphics, ClientSize.Width, ClientSize.Height, (float)clock.Elapsed.TotalSeconds, status, detail, step, fading, CanHide);
		}

		// The whole screen at a_t seconds (also used to make preview pictures).
		internal static void Render(Graphics g, int W, int H, float t, string status, string detail, int step, bool fading, bool a_canHide)
		{
			g.SmoothingMode = SmoothingMode.AntiAlias;
			g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
			// a faint amber glow in the middle and scanlines over everything
			using (var glow = new GraphicsPath()) {
				glow.AddEllipse(W * 0.15f, H * 0.05f, W * 0.7f, H * 0.8f);
				using (var brush = new PathGradientBrush(glow) { CenterColor = Color.FromArgb(26, Logo.AMBER), SurroundColors = new[] { Color.FromArgb(0, Logo.AMBER) } })
					g.FillPath(brush, glow);
			}
			using (var line = new Pen(Color.FromArgb(9, 255, 255, 255))) for (int y = 0; y < H; y += 4) g.DrawLine(line, 0, y, W, y);

			float width = Math.Min(W * 0.42f, 760f), height = Logo.Height(width);
			float top = H * 0.44f - height / 2;
			float bottom = Logo.Draw(g, new RectangleF((W - width) / 2, top, width, height), t, (t * 0.7f) % 1f);

			// what is happening, under the logo once the intro stands
			float show = Logo.Clamp((t - Logo.INTRO + 0.3f) / 0.5f);
			if (show <= 0) return;
			int a = (int)(255 * show);
			float y0 = bottom + H * 0.06f, barWidth = width * 0.8f, barX = (W - barWidth) / 2;
			using (var font = new Font("Segoe UI Semibold", Math.Max(11f, H / 70f)))
			using (var brush = new SolidBrush(Color.FromArgb(a, Logo.PAPER))) {
				var dots = new string('.', 1 + (int)(t * 2) % 3);
				var text = status.ToUpperInvariant() + (fading ? "" : dots);
				var size = g.MeasureString(status.ToUpperInvariant() + "...", font);
				g.DrawString(text, font, brush, (W - size.Width) / 2, y0);
				y0 += size.Height + 10;
			}
			// the steps as a bar of five segments, the current one sweeping
			float seg = barWidth / STEPS.Length, h = Math.Max(4f, H / 220f);
			for (int i = 0; i < STEPS.Length; i++) {
				var rect = new RectangleF(barX + i * seg + 3, y0, seg - 6, h);
				using (var back = new SolidBrush(Color.FromArgb(a / 5, Logo.AMBER))) g.FillRectangle(back, rect);
				if (i < step || fading) using (var full = new SolidBrush(Color.FromArgb(a, Logo.AMBER))) g.FillRectangle(full, rect);
				else if (i == step) {
					float p = (t * 0.6f) % 1f;
					using (var lit = new LinearGradientBrush(new RectangleF(rect.X - 1, rect.Y, rect.Width + 2, rect.Height), Color.Transparent, Color.Transparent, 0f)) {
						var blend = new ColorBlend(3) { Colors = new[] { Color.FromArgb(0, Logo.AMBER), Color.FromArgb(a, Logo.AMBER), Color.FromArgb(0, Logo.AMBER) }, Positions = new[] { 0f, Math.Max(0.01f, Math.Min(0.99f, p)), 1f } };
						lit.InterpolationColors = blend;
						g.FillRectangle(lit, rect);
					}
				}
			}
			y0 += h + 14;
			using (var font = new Font("Segoe UI", Math.Max(9.5f, H / 90f)))
			using (var brush = new SolidBrush(Color.FromArgb(a * 6 / 10, Logo.PAPER))) {
				if (detail.Length > 0) { var s = g.MeasureString(detail, font); g.DrawString(detail, font, brush, (W - s.Width) / 2, y0); }
				var tip = a_canHide && !fading ? "Taking long? Click anywhere to hide this screen: the game goes on behind it." : "TIP   " + TIPS[(int)(t / 7) % TIPS.Length];
				var ts = g.MeasureString(tip, font);
				g.DrawString(tip, font, brush, (W - ts.Width) / 2, H - ts.Height - H * 0.06f);
			}
		}

		protected override void Dispose(bool a_disposing)
		{
			if (a_disposing) frame.Dispose();
			base.Dispose(a_disposing);
		}
	}
}
