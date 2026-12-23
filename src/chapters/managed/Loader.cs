// Dreamfall Chapters 日本語化: DLL に入れた訳文を、ゲームが会話データを復元するときに差し替える。
// 訳文の引き方: 行の番号（Guid）。場面によって文が違う行は「番号#英文のハッシュ」を先に見る。
// ゲームのフォルダに dreamfallchapters_jp.txt（同じ形式、UTF-8）を置くと、その行だけ上書きできる。
using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Text;
using Dreamfall.ConversationData;
using UnityEngine;

namespace DFCJP
{
    public static class Native
    {
        [MethodImpl(MethodImplOptions.InternalCall)] public static extern IntPtr Res(int id, out int len);
        [MethodImpl(MethodImplOptions.InternalCall)] public static extern int Hook(IntPtr from, IntPtr to, IntPtr orig);
    }

    public static class Loader
    {
        public static string Dir;

        public static void Log(string s)
        {
#if DFCJP_TEST
            try { File.AppendAllText(Path.Combine(Dir ?? ".", "dfcjp_cs.txt"), s + "\n"); } catch { }
#endif
        }

        public static void Init()
        {
            Dir = Path.GetDirectoryName(Application.dataPath);
            Tr.Load();
            Hooks.Install();
            var go = new GameObject("DFCJP");
            UnityEngine.Object.DontDestroyOnLoad(go);
            go.hideFlags = HideFlags.HideAndDontSave;
            go.AddComponent<Runner>();
        }
    }

    // 訳文の表
    public static class Tr
    {
        static readonly Dictionary<string, string> byId = new Dictionary<string, string>(40000);
        static readonly Dictionary<string, string> byText = new Dictionary<string, string>();

        public static unsafe void Load()
        {
            int n;
            var p = Native.Res(3, out n);
            if (p != IntPtr.Zero && n > 0)
            {
                var b = new byte[n];
                System.Runtime.InteropServices.Marshal.Copy(p, b, 0, n);
                Parse(Encoding.UTF8.GetString(b));
            }
            try
            {
                var f = Path.Combine(Loader.Dir, "dreamfallchapters_jp.txt");
                if (File.Exists(f)) Parse(File.ReadAllText(f, Encoding.UTF8));
            }
            catch (Exception e) { Loader.Log("user text: " + e.Message); }
            Loader.Log("text " + byId.Count + " ui " + byText.Count);
        }

        static void Parse(string s)
        {
            foreach (var l0 in s.Split('\n'))
            {
                var l = l0.TrimEnd('\r').TrimStart('\ufeff');
                int t = l.IndexOf('\t');
                if (t <= 0 || l[0] == ';') continue;
                var k = l.Substring(0, t); var v = Un(l.Substring(t + 1));
                if (k[0] == '@') Movie.Add(k, v); else if (k[0] == '=') byText[Un(k.Substring(1))] = v; else byId[k] = v;
            }
        }
        static string Un(string s)
        {
            if (s.IndexOf('\\') < 0) return s;
            var b = new StringBuilder(s.Length);
            for (int i = 0; i < s.Length; i++)
                if (s[i] == '\\' && i + 1 < s.Length) { char c = s[++i]; b.Append(c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c); }
                else b.Append(s[i]);
            return b.ToString();
        }
        static uint Fnv(string s) { uint h = 2166136261; foreach (var c in Encoding.UTF8.GetBytes(s)) h = (h ^ c) * 16777619; return h; }

        public static string Line(Guid id, string en)
        {
            string r, k = id.ToString("N");
            if (en != null && byId.TryGetValue(k + "#" + Fnv(en).ToString("x8"), out r)) return r;
            return byId.TryGetValue(k, out r) ? r : null;
        }
        public static string Ui(string en) { string r; return byText.TryGetValue(en, out r) ? r : null; }
    }

    // ゲームの関数の差し替え
    public static class Hooks
    {
        const BindingFlags ALL = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;

        public static bool On(Type t, string name, Type[] args, string to, string orig)
        {
            var m = t.GetMethod(name, ALL, null, args, null);
            if (m == null) { Loader.Log("not found " + t.Name + "." + name); return false; }
            var r = Native.Hook(Ptr(m), Ptr(typeof(Hooks).GetMethod(to, ALL)), orig == null ? IntPtr.Zero : Ptr(typeof(Hooks).GetMethod(orig, ALL)));
            Loader.Log("hook " + t.Name + "." + name + " " + r);
            return r != 0;
        }
        static IntPtr Ptr(MethodBase m) { return m.MethodHandle.GetFunctionPointer(); }

        public static void Install()
        {
            On(typeof(DialogueHelper), "DeserializeLocalizedDialogue", new[] { typeof(byte[]) }, "Deser", "DeserO");
            On(typeof(NGUIText), "WrapText", new[] { typeof(string), typeof(string).MakeByRefType(), typeof(bool) }, "Wrap", "WrapO");
#if DFCJP_TEST
            On(typeof(UILabel), "set_text", new[] { typeof(string) }, "SetText", "SetTextO");
#endif
            On(typeof(FmvPlayer), "OnGUI", new Type[0], "Fmv", "FmvO");
            On(typeof(GuiTitleCards), "Show", new[] { typeof(Texture[]), typeof(float[]), typeof(string[]) }, "Cards", "CardsO");
            On(typeof(ConversationMachine), "PlayLine", new[] { typeof(DialogueLine), typeof(LocalizedText), typeof(DialogueActor), typeof(AudioClip) }, "Play", "PlayO");
        }

        // 元の処理へ飛ぶための入れ物。中身は実行時に「元の処理へ飛ぶ」命令で上書きされる
        [MethodImpl(MethodImplOptions.NoInlining)] static LocalizedDialogue DeserO(byte[] d) { for (int i = 0; i < 9; i++) if (d == null) i += d.Length; return null; }
        [MethodImpl(MethodImplOptions.NoInlining)] static bool WrapO(string s, out string f, bool k) { f = s; for (int i = 0; i < 9; i++) if (k) f += s; return k; }
        [MethodImpl(MethodImplOptions.NoInlining)] static void SetTextO(UILabel l, string s) { for (int i = 0; i < 9; i++) if (s == null) l.name = s; }

        [MethodImpl(MethodImplOptions.NoInlining)] static void FmvO(FmvPlayer l) { for (int i = 0; i < 9; i++) if (l == null) l.name = "a" + i; }
        [MethodImpl(MethodImplOptions.NoInlining)] static float PlayO(ConversationMachine m, DialogueLine d, LocalizedText t, DialogueActor a, AudioClip c) { float f = 0; for (int i = 0; i < 9; i++) if (d == null) f += c.length + i; return f; }

        [MethodImpl(MethodImplOptions.NoInlining)] static void CardsO(GuiTitleCards g, Texture[] t, float[] d, string[] l) { for (int i = 0; i < 9; i++) if (d == null) g.name = "a" + l[i]; }
        // 章題のカード（絵）: ゲームは英語以外の設定のときだけ題名を字幕でも出す。英語の設定でも出す
        static void Cards(GuiTitleCards g, Texture[] t, float[] d, string[] l)
        {
            CardsO(g, t, d, l);
            try { if (GameSettings.Instance.SubtitleLanguage == "en") g.StartCoroutine(RunCards(g, t, d, l)); } catch (Exception e) { Loader.Log("cards: " + e.Message); }
        }
        static System.Collections.IEnumerator RunCards(GuiTitleCards g, Texture[] t, float[] d, string[] l)
        {
            for (int i = 0; i < t.Length; i++)
            {
                if (t[i] == null) continue;
                yield return new WaitForSeconds(t[i] == t[0] ? g.FadeIn : g.Transition);
                if (l != null && l.Length > i && !string.IsNullOrEmpty(l[i]))
                    try
                    {
                        DialogueGui.Instance.StartDialogue(new Guid("e8217e82-6e66-41f0-8857-1d050a042330"), new Guid("b02287ed-d1b1-479d-a3f9-ff4299c423ba"), new Guid(l[i]), new ConversationMachineParameters { TextOnly = true, MinTime = d[i] - 1f });
                    }
                    catch (Exception e) { Loader.Log("cards: " + e.Message); }
                yield return new WaitForSeconds(d[i] + (t[i] == t[t.Length - 1] ? g.FadeOut : g.Transition));
            }
        }

        static void Fmv(FmvPlayer p)
        {
            FmvO(p);
            try { Movie.Draw(p); } catch (Exception e) { Loader.Log("Movie: " + e.Message); }
        }

        static readonly FieldInfo fEnd = typeof(ConversationMachine).GetField("_lineEndTime", ALL);
        // 字幕を出さない設定になっている周りの人の会話も、近くにいれば字幕を出す。声のない文は日本語に合う長さだけ出す
        static float Play(ConversationMachine m, DialogueLine d, LocalizedText t, DialogueActor a, AudioClip c)
        {
            bool hid = false;
            try
            {
                if (d.Line.HideSubtitles)
                {
                    var cam = Camera.main;
                    hid = a == null || cam == null || (a.transform.position - cam.transform.position).sqrMagnitude < 15f * 15f;
                    if (hid) d.Line.HideSubtitles = false;
                }
            }
            catch (Exception e) { Loader.Log("play: " + e.Message); }
            float n = PlayO(m, d, t, a, c);
            if (hid) d.Line.HideSubtitles = true;
            try
            {
                if (c == null && n > 0 && t != null && t.Text != null)
                {
                    float w = Math.Max(n, t.Text.Length * 0.13f + 0.5f);
                    if (fEnd != null) fEnd.SetValue(m, (float)fEnd.GetValue(m) + w - n);
                    n = w;
                }
            }
            catch (Exception e) { Loader.Log("play: " + e.Message); }
#if DFCJP_TEST
            Loader.Log("line " + (hid ? "H " : "") + (c == null ? "-" : c.name) + " " + n + " " + (t == null ? "" : t.Text));
#endif
            return n;
        }

        static LocalizedDialogue Deser(byte[] d)
        {
            var r = DeserO(d);
            if (r != null && r.LocalizedText != null)
                try
                {
                    foreach (var e in r.LocalizedText)
                    {
                        if (e.Value == null) continue;
                        var t = Tr.Line(e.Key, e.Value.Text);
                        if (t != null) e.Value.Text = t;
                    }
                }
                catch (Exception e) { Loader.Log("deser: " + e); }
            return r;
        }

        static void SetText(UILabel l, string s)
        {
            SetTextO(l, s);
#if DFCJP_TEST
            Test.Drawn(l, s);
#endif
        }

        static bool Wrap(string s, out string f, bool keep)
        {
            // プログラムや部品に直に書かれた英語は、表示する段階だけで置き換える（部品の文字を内部の名前に使う画面があるため）
            if (!string.IsNullOrEmpty(s)) { var t = Tr.Ui(s); if (t != null) s = t; }
            try { if (Wrapper.Do(s, out f, out keep)) return keep; } catch (Exception e) { Loader.Log("wrap: " + e); keep = false; }
            return WrapO(s, out f, keep);
        }
    }

    public class Runner : MonoBehaviour
    {
        static DialogueGui gui;
        // 2 行の字幕が詰まって見えるので、行の間を少しあける
        static void Spacing()
        {
            var g = DialogueGui.Instance; if (g == gui || g == null || g.Label == null) return;
            gui = g; var l = g.Label.GetComponentInChildren<UILabel>(true); if (l != null && l.spacingY < 6) l.spacingY = 6;
        }
        static bool sub;
        // 字幕は初期設定がオフなので、最初の一度だけオンにする（そのあとは設定画面のとおり）
        static void SubOn()
        {
            if (sub || GameSettings.Instance == null) return;
            sub = true;
            if (PlayerPrefs.GetInt("DFCJP_SubtitlesOn", 0) != 0) return;
            PlayerPrefs.SetInt("DFCJP_SubtitlesOn", 1);
            GameSettings.Instance.Subtitles = true;
            Loader.Log("subtitles on");
        }
        void Update()
        {
            try { Spacing(); } catch (Exception e) { Loader.Log("sp: " + e.Message); }
            try { SubOn(); } catch (Exception e) { sub = true; Loader.Log("sub: " + e.Message); }
            try { Fonts.Tick(); } catch (Exception e) { Loader.Log("Fonts: " + e.Message); }
#if DFCJP_TEST
            try { Test.Tick(); } catch (Exception e) { Loader.Log("Test: " + e); }
#endif
        }
    }

    // ゲームの書体（Open Sans）にない日本語の字を、Windows の日本語書体で描く
    public static class Fonts
    {
        static readonly HashSet<int> done = new HashSet<int>();
        static readonly string[] JP = { "BIZ UDPGothic", "Yu Gothic UI", "Meiryo", "MS PGothic" };
        static float next;
        public static void Tick()
        {
            if (Time.realtimeSinceStartup < next) return;
            next = Time.realtimeSinceStartup + 1f;
            foreach (var o in Resources.FindObjectsOfTypeAll(typeof(Font)))
            {
                var f = (Font)o;
                if (!f.dynamic || !done.Add(f.GetInstanceID())) continue;
                var l = new List<string>(f.fontNames ?? new string[0]);
                Loader.Log("font " + f.name + " [" + string.Join(",", l.ToArray()) + "]");
                l.RemoveAll(x => Array.IndexOf(JP, x) >= 0);
                l.InsertRange(Math.Min(1, l.Count), JP);
                f.fontNames = l.ToArray();
            }
        }
    }
}
