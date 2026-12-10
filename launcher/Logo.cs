// Fallout 4 Online launcher: the logo and its intro (GPL-3.0). Plain C# 5, as Launcher.cs.
//
// The mark is our own: a dial ring with a globe in it and broadcast waves on each side (a world you play with others),
// and a wordmark drawn from straight strokes on a grid, not from a font. It uses no Bethesda logo, typeface or art.
// Everything is drawn with GDI+, so the intro can animate it and it looks the same on every PC.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;

namespace Fallout4Online
{
	static class Logo
	{
		public static readonly Color AMBER = Color.FromArgb(245, 182, 40), AMBER_DIM = Color.FromArgb(150, 104, 22),
			INK = Color.FromArgb(10, 12, 17), PAPER = Color.FromArgb(236, 239, 244);

		// How long the intro takes before everything stands (seconds).
		public const float INTRO = 2.4f;

		// ---- the wordmark: letters as strokes on a 4 x 6 grid (I is one stroke wide) ----

		static readonly Dictionary<char, float[][]> GLYPHS = new Dictionary<char, float[][]> {
			{ 'F', new[] { new float[] { 0, 6, 0, 0, 4, 0 }, new float[] { 0, 2.8f, 3.2f, 2.8f } } },
			{ 'A', new[] { new float[] { 0, 6, 0, 1.4f, 1.4f, 0, 2.6f, 0, 4, 1.4f, 4, 6 }, new float[] { 0, 3.4f, 4, 3.4f } } },
			{ 'L', new[] { new float[] { 0, 0, 0, 6, 4, 6 } } },
			{ 'O', new[] { new float[] { 1.3f, 0, 2.7f, 0, 4, 1.3f, 4, 4.7f, 2.7f, 6, 1.3f, 6, 0, 4.7f, 0, 1.3f, 1.3f, 0 } } },
			{ 'U', new[] { new float[] { 0, 0, 0, 4.7f, 1.3f, 6, 2.7f, 6, 4, 4.7f, 4, 0 } } },
			{ 'T', new[] { new float[] { 0, 0, 4, 0 }, new float[] { 2, 0, 2, 6 } } },
			{ '4', new[] { new float[] { 3, 6, 3, 0, 0, 3.9f, 0, 4.2f, 4, 4.2f } } },
			{ 'N', new[] { new float[] { 0, 6, 0, 0, 4, 6, 4, 0 } } },
			{ 'I', new[] { new float[] { 0, 0, 0, 6 } } },
			{ 'E', new[] { new float[] { 4, 0, 0, 0, 0, 6, 4, 6 }, new float[] { 0, 2.8f, 3.2f, 2.8f } } },
		};
		const float STROKE = 1.25f, GAP = 1.75f, SPACE = 2.6f;

		static float GlyphWidth(char a_c) { return a_c == ' ' ? SPACE - GAP : a_c == 'I' ? 0 : 4; }

		// Width of a word in grid units (stroke included).
		public static float WordWidth(string a_text, float a_gap)
		{
			float w = 0;
			for (int i = 0; i < a_text.Length; i++) w += GlyphWidth(a_text[i]) + (i + 1 < a_text.Length ? a_gap : 0);
			return w + STROKE;
		}

		// Draws a word with its top left at a_origin, a_unit pixels per grid unit.
		public static void DrawWord(Graphics g, string a_text, PointF a_origin, float a_unit, float a_gap, Color a_color, float a_glow)
		{
			float x = a_origin.X + STROKE * a_unit / 2, y = a_origin.Y + STROKE * a_unit / 2;
			var paths = new GraphicsPath();
			foreach (var c in a_text) {
				float[][] strokes;
				if (GLYPHS.TryGetValue(c, out strokes)) {
					foreach (var s in strokes) {
						var points = new PointF[s.Length / 2];
						for (int i = 0; i < points.Length; i++) points[i] = new PointF(x + s[i * 2] * a_unit, y + s[i * 2 + 1] * a_unit);
						paths.StartFigure();
						bool closed = points.Length > 2 && points[0] == points[points.Length - 1];
						if (closed) { Array.Resize(ref points, points.Length - 1); paths.AddPolygon(points); }
						else paths.AddLines(points);
					}
				}
				x += (GlyphWidth(c) + a_gap) * a_unit;
			}
			if (a_glow > 0) {
				for (int i = 3; i >= 1; i--) {
					using (var glow = new Pen(Color.FromArgb((int)(11 * a_glow), a_color), STROKE * a_unit + i * a_unit * 0.9f) { LineJoin = LineJoin.Round, StartCap = LineCap.Round, EndCap = LineCap.Round })
						g.DrawPath(glow, paths);
				}
			}
			using (var pen = new Pen(a_color, STROKE * a_unit) { LineJoin = LineJoin.Bevel, StartCap = LineCap.Square, EndCap = LineCap.Square })
				g.DrawPath(pen, paths);
			paths.Dispose();
		}

		// ---- the emblem ----

		// a_t: 0..1 how far it has drawn in; a_pulse: 0..1 the broadcast waves' cycle (they keep moving while loading).
		public static void DrawEmblem(Graphics g, PointF c, float r, float a_t, float a_pulse)
		{
			float ring = Ease(Clamp(a_t / 0.55f)), globe = Ease(Clamp((a_t - 0.25f) / 0.5f)), waves = Clamp((a_t - 0.6f) / 0.4f);
			float w = r * 0.075f;
			// the dial: an outer ring that sweeps in, and 24 ticks
			using (var pen = new Pen(AMBER, w)) {
				if (ring > 0) g.DrawArc(pen, c.X - r, c.Y - r, r * 2, r * 2, -90, 360 * ring);
			}
			using (var tick = new Pen(AMBER_DIM, r * 0.035f)) {
				for (int i = 0; i < 24; i++) {
					if (i / 24f > ring) break;
					double a = Math.PI * 2 * i / 24 - Math.PI / 2;
					float r1 = r * (i % 6 == 0 ? 0.78f : 0.84f), r2 = r * 0.9f;
					g.DrawLine(tick, c.X + (float)Math.Cos(a) * r1, c.Y + (float)Math.Sin(a) * r1, c.X + (float)Math.Cos(a) * r2, c.Y + (float)Math.Sin(a) * r2);
				}
			}
			// the globe: a circle, two meridians, the equator and two parallels
			if (globe > 0) {
				float gr = r * 0.6f * (0.7f + 0.3f * globe);
				int alpha = (int)(255 * globe);
				var state = g.Save();
				using (var clip = new GraphicsPath()) { clip.AddEllipse(c.X - gr, c.Y - gr, gr * 2, gr * 2); g.SetClip(clip); }
				using (var fill = new SolidBrush(Color.FromArgb((int)(40 * globe), AMBER))) g.FillEllipse(fill, c.X - gr, c.Y - gr, gr * 2, gr * 2);
				using (var thin = new Pen(Color.FromArgb(alpha, AMBER), r * 0.04f)) {
					g.DrawEllipse(thin, c.X - gr * 0.5f, c.Y - gr, gr, gr * 2);
					g.DrawLine(thin, c.X, c.Y - gr, c.X, c.Y + gr);
					g.DrawLine(thin, c.X - gr, c.Y, c.X + gr, c.Y);
					float py = gr * 0.5f, px = gr * 0.866f;
					g.DrawLine(thin, c.X - px, c.Y - py, c.X + px, c.Y - py);
					g.DrawLine(thin, c.X - px, c.Y + py, c.X + px, c.Y + py);
				}
				g.Restore(state);
				using (var pen = new Pen(Color.FromArgb(alpha, AMBER), r * 0.06f)) g.DrawEllipse(pen, c.X - gr, c.Y - gr, gr * 2, gr * 2);
			}
			// broadcast waves on both sides, outside the ring: three arcs each, the brightest one moving outwards
			if (waves > 0) {
				for (int i = 0; i < 3; i++) {
					float rr = r * (1.22f + i * 0.2f);
					float lit = 1 - Math.Min(1, Math.Abs(((a_pulse * 3) % 3) - i));
					int alpha = (int)(waves * (90 + 165 * lit));
					using (var pen = new Pen(Color.FromArgb(alpha, AMBER), r * 0.07f) { StartCap = LineCap.Round, EndCap = LineCap.Round }) {
						float sweep = 56 - i * 8;
						g.DrawArc(pen, c.X - rr, c.Y - rr, rr * 2, rr * 2, -sweep / 2, sweep);
						g.DrawArc(pen, c.X - rr, c.Y - rr, rr * 2, rr * 2, 180 - sweep / 2, sweep);
					}
				}
			}
		}

		// ---- the whole logo: emblem above "FALLOUT 4", "ONLINE" between two rules ----

		// a_time: seconds since the intro began (INTRO or more: all of it shown). a_pulse loops the waves.
		// Returns the bottom of what it drew.
		public static float Draw(Graphics g, RectangleF a_box, float a_time, float a_pulse)
		{
			g.SmoothingMode = SmoothingMode.AntiAlias;
			g.PixelOffsetMode = PixelOffsetMode.HighQuality;
			float unit = a_box.Width / WordWidth("FALLOUT 4", GAP);
			float r = unit * 7.2f;
			var center = new PointF(a_box.X + a_box.Width / 2, a_box.Y + r * 1.0f + unit);
			DrawEmblem(g, center, r, Clamp(a_time / 1.4f), a_pulse);

			// FALLOUT 4, wiped in from the left
			float top = center.Y + r + unit * 3.2f;
			float wipe = Ease(Clamp((a_time - 0.9f) / 0.8f));
			if (wipe > 0) {
				var state = g.Save();
				g.SetClip(new RectangleF(a_box.X - unit * 4, top - unit * 4, (a_box.Width + unit * 8) * wipe, unit * 14));
				DrawWord(g, "FALLOUT 4", new PointF(a_box.X, top), unit, GAP, PAPER, 0.6f);
				g.Restore(state);
				// the wipe's leading edge, a bright bar
				if (wipe < 1) using (var bar = new SolidBrush(Color.FromArgb((int)(220 * (1 - wipe)), AMBER))) g.FillRectangle(bar, a_box.X + a_box.Width * wipe - unit * 0.3f, top - unit, unit * 0.6f, unit * 9);
			}

			// ONLINE, smaller and spaced out, with an amber rule on each side
			float small = unit * 0.46f, wideGap = 3.4f;
			float onlineWidth = WordWidth("ONLINE", wideGap) * small;
			float oTop = top + unit * 6 + STROKE * unit + unit * 2.4f;
			float show = Ease(Clamp((a_time - 1.6f) / 0.6f));
			if (show > 0) {
				var color = Color.FromArgb((int)(255 * show), AMBER);
				DrawWord(g, "ONLINE", new PointF(a_box.X + (a_box.Width - onlineWidth) / 2, oTop), small, wideGap, color, show);
				float mid = oTop + small * 3.5f, room = (a_box.Width - onlineWidth) / 2 - unit * 1.6f;
				using (var rule = new Pen(color, unit * 0.32f)) {
					g.DrawLine(rule, a_box.X + room * (1 - show) + unit * 0.2f, mid, a_box.X + room, mid);
					g.DrawLine(rule, a_box.Right - room, mid, a_box.Right - room * (1 - show) - unit * 0.2f, mid);
				}
			}
			return oTop + small * 7;
		}

		// The height Draw needs for a box this wide.
		public static float Height(float a_width)
		{
			float unit = a_width / WordWidth("FALLOUT 4", GAP);
			return unit * 7.2f * 2 + unit * 4.2f + unit * 6 + STROKE * unit + unit * 2.4f + unit * 0.46f * 7;
		}

		public static float Clamp(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
		public static float Ease(float v) { return 1 - (1 - v) * (1 - v) * (1 - v); }
	}
}
