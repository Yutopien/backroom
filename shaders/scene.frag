#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;

out vec4 FragColor;

uniform sampler2D uTexture;

uniform vec3 uViewPos;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform float uAmbient;
uniform vec2 uResolution;

const int MAX_LIGHTS = 16;
uniform int uLightCount;
uniform vec3 uLightPositions[MAX_LIGHTS];
uniform vec3 uLightColors[MAX_LIGHTS];
uniform float uLightIntensities[MAX_LIGHTS];
uniform float uLightRanges[MAX_LIGHTS];

void main() {
    vec3 albedo = texture(uTexture, vTexCoord).rgb;
    vec3 normal = normalize(vNormal);

    vec3 lighting = albedo * uAmbient;

    for (int i = 0; i < uLightCount; ++i) {
        vec3 toLight = uLightPositions[i] - vWorldPos;
        float distanceToLight = length(toLight);
        if (distanceToLight > uLightRanges[i]) continue;

        vec3 lightDir = toLight / max(distanceToLight, 0.0001);
        float diffuse = max(dot(normal, lightDir), 0.0);

        // 距离衰减：常数项 + 一次项 + 二次项
        float attenuation = 1.0 / (1.0 + 0.14 * distanceToLight +
                                   0.035 * distanceToLight * distanceToLight);

        lighting += albedo * uLightColors[i] * uLightIntensities[i] *
                    diffuse * attenuation;
    }

    float cameraDistance = length(uViewPos - vWorldPos);
    float fogFactor = clamp((cameraDistance - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
    vec3 finalColor = mix(lighting, uFogColor, fogFactor);

    // 轻微暗角，增强后室压抑感（不做全屏强闪）
    vec2 screenUV = gl_FragCoord.xy / max(uResolution, vec2(1.0));
    float edge = distance(screenUV, vec2(0.5));
    float vignette = mix(0.62, 1.0, 1.0 - smoothstep(0.42, 0.92, edge));
    finalColor *= vignette;

    FragColor = vec4(finalColor, 1.0);
}
