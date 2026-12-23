// 動画（FmvPlayer）に日本語の字幕を重ねる。表の行は「@動画の名前|始まり|終わり<TAB>文」
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Reflection;
using UnityEngine;

namespace DFCJP
{
    public static class Movie
    {
        class Sub { public float A, B; public string T; }
        static readonly Dictionary<string, List<Sub>> all = new Dictionary<string, List<Sub>>();
        static readonly FieldInfo fTex = typeof(FmvPlayer).GetField("_movieTexture", BindingFlags.NonPublic | BindingFlags.Instance);
        static readonly FieldInfo fSnd = typeof(FmvPlayer).GetField("_audioSource", BindingFlags.NonPublic | BindingFlags.Instance);
        static Font font; static GUIStyle style; static Texture2D black;

        public static void Add(string k, string v)
        {
            var p = k.Substring(1).Split('|'); if (p.Length != 3) return;
            List<Sub> l; if (!all.TryGetValue(p[0], out l)) all[p[0]] = l = new List<Sub>();
            l.Add(new Sub { A = float.Parse(p[1], CultureInfo.InvariantCulture), B = float.Parse(p[2], CultureInfo.InvariantCulture), T = v });
        }

        // 元の描画のすぐあとに呼ばれる
        public static void Draw(FmvPlayer player)
        {
            if (Event.current.type != EventType.Repaint) return;
            var m = fTex.GetValue(player) as MovieTexture; var a = fSnd.GetValue(player) as AudioSource;
            List<Sub> l; if (m == null || a == null || !all.TryGetValue(m.name, out l)) return;
            float t = a.time; string s = null;
            foreach (var x in l) if (t >= x.A && t < x.B) { s = x.T; break; }
            if (s == null) return;
            float w = Screen.width, h = Screen.height, mh = Math.Min(h, w * m.height / Math.Max(1, m.width));
            int px = Math.Max(12, (int)(mh * 0.036f));
            if (style == null)
            {
                font = Font.CreateDynamicFontFromOSFont(new[] { "BIZ UDPGothic", "Yu Gothic UI", "Meiryo", "MS PGothic" }, px);
                black = new Texture2D(1, 1); black.SetPixel(0, 0, Color.white); black.Apply();
                style = new GUIStyle { font = font, alignment = TextAnchor.MiddleCenter, wordWrap = false };
                style.normal.textColor = Color.white;
                UnityEngine.Object.DontDestroyOnLoad(font); UnityEngine.Object.DontDestroyOnLoad(black);
            }
            style.fontSize = px;
            // 長い文は句読点の近くで 2 行に分ける（幅はおよそ 38 字）
            s = Split(s, 38);
            int n = s.IndexOf('\n') < 0 ? 1 : 2; float bh = px * (n * 1.3f + 0.5f); var r = new Rect(0, (h + mh) / 2 - bh, w, bh);
            var c = GUI.color;
            GUI.color = new Color(0, 0, 0, 0.8f); GUI.DrawTexture(r, black);
            GUI.color = Color.black; style.normal.textColor = Color.black; GUI.Label(new Rect(r.x + 2, r.y + 2, r.width, r.height), s, style);
            GUI.color = c; style.normal.textColor = new Color(1f, 0.95f, 0.7f); GUI.Label(r, s, style);
        }

        static string Split(string s, int max)
        {
            if (s.Length <= max) return s;
            int mid = s.Length / 2, best = -1;
            for (int i = 4; i < s.Length - 4; i++) if ("、。！？―".IndexOf(s[i]) >= 0 && "、。！？―」".IndexOf(s[i + 1]) < 0 && (best < 0 || Math.Abs(i - mid) < Math.Abs(best - mid))) best = i;
            if (best < 0 || Math.Max(best, s.Length - best) > max) best = mid;
            return s.Substring(0, best + 1) + "\n" + s.Substring(best + 1).TrimStart(' ');
        }
    }
}
