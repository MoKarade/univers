#version 450
/* Passage de l'image en grande dynamique (sRGB linéaire CIE 1931) vers l'image finale :
   Reinhard sur la luminance (conserve les vraies teintes stellaires et galactiques dans les deux modes
   100 % mesuré et Meilleur rendu, avec désaturation douce uniquement aux très hautes lumières Y > 3),
   puis courbe sRGB (CEI 61966-2-1). */
layout(set = 0, binding = 0) uniform sampler2D hdr;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(push_constant) uniform Pc { vec4 p; } pc;      /* p.x : part photo (asinh doux, 0 à 1) ; p.y : pose automatique (pose_auto.h, 1 = aucune) */
vec3 srgb(vec3 c) {
    vec3 hi = 1.055 * pow(max(c, vec3(0.0031308)), vec3(1.0 / 2.4)) - 0.055;
    return mix(12.92 * max(c, vec3(0.0)), hi, step(0.0031308, c));
}
void main() {
    /* borne avant tout calcul : une somme de points qui déborde les 16 bits (inf) donnait des pixels noirs (NaN) (audit A2) */
    vec3 c = clamp(texture(hdr, uv).rgb, vec3(0.0), vec3(6.0e4)) * (pc.p.y > 0.0 ? pc.p.y : 1.0);
    float Y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    /* Reinhard sur la luminance CIE : préserve la chromaticité exacte (cohérence 100 % mesuré == Meilleur rendu),
       avec désaturation douce uniquement aux très hautes lumières (Y > 3, comme l'œil et les capteurs). */
    float L = Y / (1.0 + Y);
    vec3 nu = Y > 1.0e-7 ? mix(c * (L / Y), vec3(L), smoothstep(3.0, 20.0, Y)) : vec3(0.0);
    /* Mode photo (étirement asinh doux, Lupton et al. 2004) : beta = 0,25 + micro-pied 2e-4 pour révéler les bras faibles
       tout en gardant le fond cosmique strictement noir (sans amplification ×5,4 du fond). */
    if (pc.p.x > 0.0 && Y > 2.0e-4) {
        const float beta = 0.25;
        float Yp = max(Y - 2.0e-4, 0.0);
        float La = asinh(Yp / beta) / asinh(1.0 / beta);
        vec3 ph = mix(c * (La / Y), vec3(min(La, 1.0)), smoothstep(3.0, 20.0, Y));
        nu = mix(nu, clamp(ph, 0.0, 1.0), clamp(pc.p.x, 0.0, 1.0));
    }
    o = vec4(srgb(clamp(nu, 0.0, 1.0)), 1.0);
}
