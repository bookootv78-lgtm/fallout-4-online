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

		// 0.4.8: "Start a new character" (mic's wish): this file tells the plugin (AltStart.cpp, LauncherAskedNewCharacter)
		// to start a new game at the main menu instead of loading the newest save. The plugin removes it once read.
		public static string NewCharacterFile
		{
			get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), @"My Games\Fallout4\F4SE\F4Online-new-character.txt"); }
		}

		public static bool AskNewCharacter()
		{
			try {
				Directory.CreateDirectory(Path.GetDirectoryName(NewCharacterFile));
				File.WriteAllText(NewCharacterFile, "new");
				Program.Log("new character asked for");
				return true;
			} catch (Exception e) { Program.Log("could not ask for a new character: " + e.Message); return false; }
		}

		public static void ForgetNewCharacter()
		{
			try { if (File.Exists(NewCharacterFile)) { File.Delete(NewCharacterFile); Program.Log("an old new-character request removed"); } } catch { }
		}

		static readonly string[] STEPS = { "Checking for updates", "Starting Steam", "Starting Fallout 4", "Loading your character", "Joining the server" };
		static readonly string[] LABELS = { "UPDATES", "STEAM", "GAME", "CHARACTER", "SERVER" };
		// Under the steps: what to expect (the launcher sets it: a new character or a saved one).
		public string Note = "";
		public const string NOTE_NEW = "The first load can take a few minutes. You'll spawn directly in Diamond City to create your character.";
		public const string NOTE_SAVED = "Loading can take a minute or two. You'll pick up right where you left off, on the server.";
		static readonly string[] TIPS = {
			"There is no fast travel on the server: the Commonwealth is walked, together.",
			"Go down in a fight and another player can revive you with a stimpak.",
			"Press F1 in the game for the Fallout 4 Online menu.",
			"Type !help in the chat for the server's commands.",
			"Lost the connection? Press F1 and Join the server again.",
			"Diamond City is where every new character starts, safe for the first 30 seconds.",
			"F11 is photo mode.",
		};

		readonly Stopwatch clock = Stopwatch.StartNew();
		readonly Timer frame = new Timer { Interval = 16 };
		string status = "", detail = "";
		int step;
		bool fading;
		Action fadeDone;
		// The "Start a new character" button: offered until the game reaches its main menu (the plugin decides there).
		// 0 hidden, 1 offered, 2 asks to click again (5 s), 3 chosen.
		public int NewCharacter;
		DateTime confirmUntil;
		RectangleF newCharacterBox;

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
			MouseClick += delegate (object s, MouseEventArgs e) {
				if ((NewCharacter == 1 || NewCharacter == 2) && newCharacterBox.Contains(e.Location)) {
					if (NewCharacter == 1) { NewCharacter = 2; confirmUntil = DateTime.Now.AddSeconds(5); }
					else if (AskNewCharacter()) { NewCharacter = 3; Note = NOTE_NEW; }
					return;
				}
				if (CanHide) Finish(null);
			};
			MouseMove += delegate (object s, MouseEventArgs e) {
				Cursor = (NewCharacter == 1 || NewCharacter == 2) && newCharacterBox.Contains(e.Location) ? Cursors.Hand : Cursors.WaitCursor;
			};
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
		// Said again on every check of the game: a game window that comes up later can land over it otherwise.
		public void Cover(bool a_on)
		{
			TopMost = a_on;
			if (a_on && IsHandleCreated) SetWindowPos(Handle, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}

		static readonly IntPtr HWND_TOPMOST = new IntPtr(-1);
		const uint SWP_NOSIZE = 0x0001, SWP_NOMOVE = 0x0002, SWP_NOACTIVATE = 0x0010;
		[System.Runtime.InteropServices.DllImport("user32.dll")]
		static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int x, int y, int cx, int cy, uint flags);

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
			if (NewCharacter == 2 && DateTime.Now > confirmUntil) NewCharacter = 1;
			Render(e.Graphics, ClientSize.Width, ClientSize.Height, (float)clock.Elapsed.TotalSeconds, status, detail, Note, step, fading, CanHide);
			newCharacterBox = RenderNewCharacter(e.Graphics, ClientSize.Width, ClientSize.Height, (float)clock.Elapsed.TotalSeconds, fading ? 0 : NewCharacter);
		}

		static readonly string[] NEW_CHARACTER_TEXT = { "", "START A NEW CHARACTER", "CLICK AGAIN: A NEW CHARACTER", "NEW CHARACTER CHOSEN" };

		// The button in the top right corner, once the intro stands. Returns where it is (empty when hidden).
		internal static RectangleF RenderNewCharacter(Graphics g, int W, int H, float t, int a_state)
		{
			float show = Logo.Clamp((t - Logo.INTRO + 0.3f) / 0.5f);
			if (a_state <= 0 || a_state >= NEW_CHARACTER_TEXT.Length || show <= 0) return RectangleF.Empty;
			int a = (int)(255 * show);
			g.SmoothingMode = SmoothingMode.AntiAlias;
			using (var font = new Font("Segoe UI Semibold", Math.Max(9f, H / 100f))) {
				var text = NEW_CHARACTER_TEXT[a_state];
				var size = g.MeasureString(text, font);
				float h = size.Height * 1.9f, w = size.Width + h, x = W - w - H * 0.03f, y = H * 0.03f;
				var box = new RectangleF(x, y, w, h);
				bool lit = a_state >= 2;
				using (var pill = MainForm.Rounded(Rectangle.Round(box), (int)(h / 2)))
				using (var fill = new SolidBrush(Color.FromArgb(lit ? a : a * 85 / 100, lit ? Logo.AMBER : Color.FromArgb(20, 24, 32))))
				using (var edge = new Pen(Color.FromArgb(a / 2, Logo.AMBER), 1f)) { g.FillPath(fill, pill); g.DrawPath(edge, pill); }
				using (var brush = new SolidBrush(Color.FromArgb(a, lit ? Logo.INK : Logo.PAPER))) g.DrawString(text, font, brush, x + (w - size.Width) / 2, y + (h - size.Height) / 2);
				if (a_state == 2) {
					using (var small = new Font("Segoe UI", Math.Max(8.5f, H / 115f)))
					using (var brush = new SolidBrush(Color.FromArgb(a * 7 / 10, Logo.PAPER))) {
						const string NOTE = "Your current character stays on your PC; the server starts you fresh.";
						var ns = g.MeasureString(NOTE, small);
						g.DrawString(NOTE, small, brush, x + w - ns.Width, y + h + 6);
					}
				}
				return box;
			}
		}

		// The whole screen at a_t seconds (also used to make preview pictures).
		internal static void Render(Graphics g, int W, int H, float t, string status, string detail, string a_note, int step, bool fading, bool a_canHide)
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

			float width = Math.Min(W * 0.36f, 680f), height = Logo.Height(width);
			float top = H * 0.4f - height / 2;
			float bottom = Logo.Draw(g, new RectangleF((W - width) / 2, top, width, height), t, (t * 0.7f) % 1f);

			// what is happening, under the logo once the intro stands
			float show = Logo.Clamp((t - Logo.INTRO + 0.3f) / 0.5f);
			if (show <= 0) return;
			int a = (int)(255 * show);
			float y0 = bottom + H * 0.055f, barWidth = Math.Min(width * 0.9f, 640f), barX = (W - barWidth) / 2;
			using (var font = new Font("Segoe UI Semibold", Math.Max(11f, H / 72f)))
			using (var brush = new SolidBrush(Color.FromArgb(a, Logo.PAPER))) {
				var dots = new string('.', 1 + (int)(t * 2) % 3);
				var text = status.ToUpperInvariant() + (fading ? "" : dots);
				var size = g.MeasureString(status.ToUpperInvariant() + "...", font);
				g.DrawString(text, font, brush, (W - size.Width) / 2, y0);
				y0 += size.Height + H * 0.012f;
			}

			// the steps: a thin track that fills as the start goes on, a node per step and its name under it
			float track = Math.Max(3f, H / 300f), node = Math.Max(9f, H / 95f);
			float done = fading ? STEPS.Length - 1 : Math.Min(step + 0.5f + 0.4f * (float)Math.Sin(t * 2.2) * 0.25f, STEPS.Length - 1);
			float fillTo = barX + barWidth * done / (STEPS.Length - 1);
			using (var back = new SolidBrush(Color.FromArgb(a / 6, Logo.PAPER))) g.FillRectangle(back, barX, y0 + node / 2 - track / 2, barWidth, track);
			using (var fill = new LinearGradientBrush(new RectangleF(barX - 1, y0, Math.Max(2, fillTo - barX + 2), node), Color.FromArgb(a / 3, Logo.AMBER), Color.FromArgb(a, Logo.AMBER), 0f))
				g.FillRectangle(fill, barX, y0 + node / 2 - track / 2, Math.Max(0, fillTo - barX), track);
			using (var glow = new SolidBrush(Color.FromArgb(a / 4, Logo.AMBER))) g.FillEllipse(glow, fillTo - node, y0 + node / 2 - node, node * 2, node * 2);
			using (var label = new Font("Segoe UI Semibold", Math.Max(7.5f, H / 125f)))
				for (int i = 0; i < STEPS.Length; i++) {
					float cx = barX + barWidth * i / (STEPS.Length - 1);
					bool past = i < step || fading, now = i == step && !fading;
					var c = past || now ? Logo.AMBER : Color.FromArgb(70, 76, 90);
					using (var ring = new Pen(Color.FromArgb(a, c), Math.Max(1.5f, node / 6)))
					using (var inner = new SolidBrush(Color.FromArgb(a, past ? Logo.AMBER : Logo.INK))) {
						g.FillEllipse(inner, cx - node / 2, y0, node, node);
						g.DrawEllipse(ring, cx - node / 2, y0, node, node);
					}
					if (now) {
						float pulse = (t * 1.2f) % 1f, r = node * (0.6f + pulse);
						using (var halo = new Pen(Color.FromArgb((int)(a * (1 - pulse) * 0.8f), Logo.AMBER), 1.5f)) g.DrawEllipse(halo, cx - r, y0 + node / 2 - r, r * 2, r * 2);
					}
					var name = LABELS[i];
					var ls = g.MeasureString(name, label);
					using (var brush = new SolidBrush(Color.FromArgb(now ? a : past ? a * 7 / 10 : a * 4 / 10, now ? Logo.AMBER : Logo.PAPER)))
						g.DrawString(name, label, brush, cx - ls.Width / 2, y0 + node + H * 0.008f);
				}
			y0 += node + H * 0.05f;

			// what to expect, and anything the launcher adds
			using (var font = new Font("Segoe UI", Math.Max(9.5f, H / 88f)))
			using (var brush = new SolidBrush(Color.FromArgb(a * 7 / 10, Logo.PAPER))) {
				foreach (var line in new[] { a_note, detail }) {
					if (string.IsNullOrEmpty(line)) continue;
					var ls = g.MeasureString(line, font);
					g.DrawString(line, font, brush, (W - ls.Width) / 2, y0);
					y0 += ls.Height + 4;
				}
			}

			// the tip bar: a panel at the bottom with an amber TIP badge, the tips fading one into the next, and a dot per tip
			float pw = Math.Min(W * 0.62f, 1040f), ph = Math.Max(44f, H / 18f), px = (W - pw) / 2, py = H - ph - H * 0.055f;
			using (var panel = MainForm.Rounded(Rectangle.Round(new RectangleF(px, py, pw, ph)), (int)(ph / 2)))
			using (var fill = new SolidBrush(Color.FromArgb(a * 85 / 100, 20, 24, 32)))
			using (var edge = new Pen(Color.FromArgb(a / 3, Logo.AMBER), 1f)) { g.FillPath(fill, panel); g.DrawPath(edge, panel); }
			using (var badgeFont = new Font("Segoe UI Black", Math.Max(8f, ph / 4.4f)))
			using (var tipFont = new Font("Segoe UI", Math.Max(9.5f, ph / 3.3f))) {
				string badge = a_canHide && !fading ? "TAKING LONG?" : "TIP";
				var bs = g.MeasureString(badge, badgeFont);
				float bw = bs.Width + ph * 0.5f, bh = ph * 0.52f, bx = px + ph * 0.3f, by = py + (ph - bh) / 2;
				using (var pill = MainForm.Rounded(Rectangle.Round(new RectangleF(bx, by, bw, bh)), (int)(bh / 2)))
				using (var amber = new SolidBrush(Color.FromArgb(a, Logo.AMBER))) g.FillPath(amber, pill);
				using (var ink = new SolidBrush(Color.FromArgb(a, Logo.INK))) g.DrawString(badge, badgeFont, ink, bx + (bw - bs.Width) / 2, by + (bh - bs.Height) / 2);
				const float EACH = 7f;
				int index = (int)(t / EACH) % TIPS.Length;
				float into = t % EACH, fade = Math.Min(Logo.Clamp(into / 0.6f), Logo.Clamp((EACH - into) / 0.6f));
				string text = a_canHide && !fading ? "Click anywhere to hide this screen. The game keeps loading behind it." : TIPS[index];
				if (a_canHide && !fading) fade = 1;
				float textX = bx + bw + ph * 0.35f, dotsW = TIPS.Length * ph * 0.22f;
				var ts = g.MeasureString(text, tipFont);
				using (var brush = new SolidBrush(Color.FromArgb((int)(a * fade * 0.9f), Logo.PAPER)))
				using (var clip = new Region(new RectangleF(textX, py, pw - (textX - px) - dotsW - ph * 0.5f, ph))) {
					var state = g.Save();
					g.Clip = clip;
					g.DrawString(text, tipFont, brush, textX, py + (ph - ts.Height) / 2);
					g.Restore(state);
				}
				for (int i = 0; i < TIPS.Length; i++) {
					float d = ph * 0.11f, dx = px + pw - ph * 0.45f - dotsW + i * ph * 0.22f, dy = py + ph / 2 - d / 2;
					using (var dot = new SolidBrush(Color.FromArgb(i == index ? a : a / 4, i == index ? Logo.AMBER : Logo.PAPER))) g.FillEllipse(dot, dx, dy, d, d);
				}
			}
		}

		protected override void Dispose(bool a_disposing)
		{
			if (a_disposing) frame.Dispose();
			base.Dispose(a_disposing);
		}
	}
}
