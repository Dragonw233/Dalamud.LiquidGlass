using System;
using System.Text.Json;
using System.Text.Json.Serialization;
using Dalamud.LiquidGlass.Interop;

namespace Dalamud.LiquidGlass.Theming;

public sealed class HexColorJsonConverter : JsonConverter<LGColor>
{
    public override LGColor Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options)
    {
        if (reader.TokenType == JsonTokenType.String)
        {
            var str = reader.GetString();
            return string.IsNullOrWhiteSpace(str) ? new LGColor(1f, 1f, 1f, 1f) : LGColor.FromHex(str);
        }
        return new LGColor(1f, 1f, 1f, 1f);
    }

    public override void Write(Utf8JsonWriter writer, LGColor value, JsonSerializerOptions options)
    {
        writer.WriteStringValue(value.ToHex());
    }
}

public sealed class ThemePaletteTokens
{
    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor AccentTop { get; set; } = new(0.28f, 0.76f, 1.00f, 0.94f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor AccentBottom { get; set; } = new(0.14f, 0.48f, 0.92f, 0.94f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor AccentGlow { get; set; } = new(0.24f, 0.72f, 1.00f, 0.46f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor SecondaryTop { get; set; } = new(0.24f, 0.92f, 0.70f, 0.94f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor SecondaryBottom { get; set; } = new(0.10f, 0.68f, 0.50f, 0.94f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor DangerTop { get; set; } = new(1.00f, 0.40f, 0.46f, 0.94f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor DangerBottom { get; set; } = new(0.80f, 0.18f, 0.28f, 0.94f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor GlassTintTop { get; set; } = new(0.72f, 0.86f, 1.00f, 1.00f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor GlassTintBottom { get; set; } = new(0.08f, 0.13f, 0.24f, 1.00f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor TextPrimary { get; set; } = new(1.00f, 1.00f, 1.00f, 1.00f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor TextSecondary { get; set; } = new(0.93f, 0.96f, 1.00f, 0.94f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor TextMuted { get; set; } = new(0.84f, 0.90f, 0.96f, 0.84f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor TextSuccess { get; set; } = new(0.42f, 1.00f, 0.70f, 1.00f);

    [JsonConverter(typeof(HexColorJsonConverter))]
    public LGColor TextWarning { get; set; } = new(1.00f, 0.84f, 0.44f, 1.00f);
}

public sealed class ThemeOpticsTokens
{
    public float BlurAmount { get; set; } = 0.46f;
    public float RefractionStrength { get; set; } = 32.0f;
    public float BevelWidth { get; set; } = 30.0f;
    public float ChromaticDispersion { get; set; } = 0.22f;
    public float SpecularIntensity { get; set; } = 1.38f;
    public float Vibrancy { get; set; } = 1.24f;
    public float NoiseIntensity { get; set; } = 0.016f;
    public float TintDensity { get; set; } = 0.18f;
}

public sealed class ThemeSpringTokens
{
    public float WindowDragOmega { get; set; } = 26.0f;
    public float WindowDragZeta { get; set; } = 0.56f;
    public float ScaleOmega { get; set; } = 32.0f;
    public float ScaleZeta { get; set; } = 0.46f;
    public float LayoutOmega { get; set; } = 24.0f;
    public float LayoutZeta { get; set; } = 0.66f;
}

public sealed class ThemeRadiusTokens
{
    public float WindowRadius { get; set; } = 26.0f;
    public float CardRadius { get; set; } = 18.0f;
    public float ControlRadius { get; set; } = 12.0f;
}

public sealed class ThemeConfig
{
    public string Id { get; set; } = "glacier-aether";
    public string Name { get; set; } = "冰川星晶";
    public string FontFamily { get; set; } = "Microsoft YaHei UI";
    public ThemePaletteTokens Colors { get; set; } = new();
    public ThemeOpticsTokens Optics { get; set; } = new();
    public ThemeSpringTokens Springs { get; set; } = new();
    public ThemeRadiusTokens Radii { get; set; } = new();

    public ThemeConfig Clone()
    {
        var json = JsonSerializer.Serialize(this, ThemeJsonContext.Options);
        return JsonSerializer.Deserialize<ThemeConfig>(json, ThemeJsonContext.Options) ?? new ThemeConfig();
    }

    public static ThemeConfig[] CreateBuiltInPresets() =>
    [
        new ThemeConfig
        {
            Id = "glacier-aether",
            Name = "冰川星晶",
            FontFamily = "Microsoft YaHei UI",
            Colors = new ThemePaletteTokens
            {
                AccentTop = new(0.28f, 0.76f, 1.00f, 0.94f),
                AccentBottom = new(0.14f, 0.48f, 0.92f, 0.94f),
                AccentGlow = new(0.24f, 0.72f, 1.00f, 0.46f),
                SecondaryTop = new(0.24f, 0.92f, 0.70f, 0.94f),
                SecondaryBottom = new(0.10f, 0.68f, 0.50f, 0.94f),
                GlassTintTop = new(0.72f, 0.86f, 1.00f, 1.00f),
                GlassTintBottom = new(0.08f, 0.13f, 0.24f, 1.00f),
            },
        },
        new ThemeConfig
        {
            Id = "dalamud-crimson",
            Name = "卫月绯琉",
            FontFamily = "Microsoft YaHei UI",
            Colors = new ThemePaletteTokens
            {
                AccentTop = new(1.00f, 0.36f, 0.48f, 0.94f),
                AccentBottom = new(0.78f, 0.16f, 0.30f, 0.94f),
                AccentGlow = new(1.00f, 0.28f, 0.42f, 0.46f),
                SecondaryTop = new(1.00f, 0.68f, 0.30f, 0.94f),
                SecondaryBottom = new(0.86f, 0.42f, 0.14f, 0.94f),
                GlassTintTop = new(1.00f, 0.76f, 0.84f, 1.00f),
                GlassTintBottom = new(0.20f, 0.08f, 0.14f, 1.00f),
            },
        },
        new ThemeConfig
        {
            Id = "dawnbreak-gold",
            Name = "拂晓流金",
            FontFamily = "Microsoft YaHei UI",
            Colors = new ThemePaletteTokens
            {
                AccentTop = new(1.00f, 0.78f, 0.30f, 0.94f),
                AccentBottom = new(0.84f, 0.54f, 0.14f, 0.94f),
                AccentGlow = new(1.00f, 0.74f, 0.24f, 0.46f),
                SecondaryTop = new(0.46f, 0.80f, 1.00f, 0.94f),
                SecondaryBottom = new(0.24f, 0.54f, 0.90f, 0.94f),
                GlassTintTop = new(1.00f, 0.92f, 0.74f, 1.00f),
                GlassTintBottom = new(0.18f, 0.14f, 0.08f, 1.00f),
            },
        },
        new ThemeConfig
        {
            Id = "emerald-sylvan",
            Name = "翡翠幻晶",
            FontFamily = "Microsoft YaHei UI",
            Colors = new ThemePaletteTokens
            {
                AccentTop = new(0.24f, 0.92f, 0.68f, 0.94f),
                AccentBottom = new(0.10f, 0.64f, 0.46f, 0.94f),
                AccentGlow = new(0.20f, 0.88f, 0.64f, 0.46f),
                SecondaryTop = new(0.64f, 0.90f, 0.34f, 0.94f),
                SecondaryBottom = new(0.40f, 0.66f, 0.18f, 0.94f),
                GlassTintTop = new(0.76f, 1.00f, 0.90f, 1.00f),
                GlassTintBottom = new(0.06f, 0.16f, 0.14f, 1.00f),
            },
        },
    ];
}

internal static class ThemeJsonContext
{
    public static readonly JsonSerializerOptions Options = new()
    {
        WriteIndented = true,
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        ReadCommentHandling = JsonCommentHandling.Skip,
        AllowTrailingCommas = true,
    };
}
