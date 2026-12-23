// 日本語の折り返し: 文節の切れ目を優先し、禁則を守る。日本語のない文は元の処理に任せる。
using System;
using System.Collections.Generic;
using System.Text;
using UnityEngine;

namespace DFCJP
{
    public static class Wrapper
    {
        const string NOHEAD = "、。，．・：；？！ー―…‥ゝゞヽヾ々）］｝」』】〕〉》”’ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ～〜％℃)]}!?,.:;%";
        const string NOTAIL = "（［｛「『【〔〈《“‘([{";
        const int SEGMAX = 14;
        static bool In(string s, char c) { return s.IndexOf(c) >= 0; }
        static bool Hira(char c) { return c >= 0x3041 && c <= 0x309f; }
        static bool Kata(char c) { return c >= 0x30a1 && c <= 0x30fe && c != 0x30fb; }
        static bool Kanji(char c) { return c >= 0x3400 && c <= 0x9fff; }
        static bool Jp(char c) { return c >= 0x3000 && c <= 0x9fff || c >= 0xff00 && c <= 0xffef; }

        // 文節の切れ目らしい所: 句読点の後ろ、開き括弧の前、ひらがなからほかの字へ移る所
        static bool Seg(char c, char n)
        {
            if (c <= ' ' || n <= ' ') return true;
            if (In(NOTAIL, c)) return false;
            if (In(NOTAIL, n)) return true;
            if (In(NOHEAD, n)) return false;
            if (In("、。，．！？!?…―—」』）］】〉》", c)) return true;
            if (In("がはを", c) && In("おご", n)) return true;
            return Hira(c) && !Hira(n) && n != 'ー' && c != 'お' && c != 'ご';
        }
        static bool Seg2(char c, char n) { return Seg(c, n) || (c == '・' && !In(NOHEAD, n)) || (Kata(c) && Kanji(n)) || (Kanji(c) && Kata(n)); }
        static bool Long(Func<char, char, bool> f, List<char> v, int k)
        {
            int a = k - 1, b = k;
            while (b + 1 < v.Count && b - a < SEGMAX && !f(v[b], v[b + 1])) b++;
            while (a > 0 && b - a < SEGMAX && !f(v[a - 1], v[a])) a--;
            return b - a + 1 > SEGMAX;
        }
        // v[k] の前で折れるか
        static bool Can(List<char> v, int k)
        {
            char c = v[k - 1], n = v[k];
            if (c <= ' ') return true;
            if (n <= ' ') return false;
            if (c < 0x2000 && n < 0x2000) return false;
            if (In(NOHEAD, n) || In(NOTAIL, c)) return false;
            if (c >= '0' && c <= '9') return false;
            if (Seg(c, n)) return true;
            if (!Long(Seg, v, k)) return false;
            return Seg2(c, n) || Long(Seg2, v, k);
        }

        // 戻り値 false: 元の処理に任せる
        public static bool Do(string text, out string res, out bool fits)
        {
            res = text; fits = false;
            if (string.IsNullOrEmpty(text)) return false;
            bool jp = false;
            foreach (var c in text) if (Jp(c)) { jp = true; break; }
            float lh = NGUIText.finalLineHeight; int width = NGUIText.rectWidth;
            if (!jp || width < 1 || NGUIText.rectHeight < 1 || lh < 1f) return false;
            int max = NGUIText.maxLines > 0 ? NGUIText.maxLines : 1000000;
            max = Mathf.FloorToInt(Mathf.Min(max, NGUIText.rectHeight / lh) + 0.01f);
            if (max == 0) return false;
            NGUIText.Prepare(text);
            var sb = new StringBuilder(text.Length + 8);
            var v = new List<char>(); var at = new List<int>(); var w = new List<float>();
            int lines = 0, p = 0; fits = true;
            while (p <= text.Length)
            {
                // 1 段落ぶんの見える字を集める（色や太字の印は飛ばす）
                v.Clear(); at.Clear(); w.Clear();
                int i = p, start = p, prev = 0;
                while (i < text.Length && text[i] != '\n')
                {
                    if (NGUIText.encoding) { int j = i; if (NGUIText.ParseSymbol(text, ref j) && j > i) { i = j; continue; } }
                    float g = NGUIText.GetGlyphWidth(text[i], prev);
                    v.Add(text[i]); at.Add(i); w.Add(g == 0f ? 0f : g + NGUIText.finalSpacingX); prev = text[i]; i++;
                }
                int s = 0;
                for (;;)
                {
                    float x = 0; int k = s;
                    while (k < v.Count && (Mathf.RoundToInt(width - x - w[k]) >= 0 || k == s || v[k] == ' ')) { x += w[k]; k++; }
                    if (++lines > max) { res = sb.ToString(); fits = false; return true; }
                    if (k >= v.Count) { sb.Append(text, start, i - start); break; }
                    int b = k;
                    while (b > s && !Can(v, b)) b--;
                    if (b == s) { b = k; while (b > s + 1 && (In(NOHEAD, v[b]) || In(NOTAIL, v[b - 1]))) b--; }
                    sb.Append(text.Substring(start, at[b] - start).TrimEnd(' ')).Append('\n');
                    start = at[b]; s = b;
                }
                if (i < text.Length) sb.Append('\n');
                p = i + 1;
            }
            res = sb.ToString();
            return true;
        }
    }
}
