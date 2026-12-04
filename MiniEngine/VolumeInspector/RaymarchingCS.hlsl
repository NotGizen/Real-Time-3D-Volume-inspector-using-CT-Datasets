RWTexture2D<float4> OutColor : register(u0);
Texture3D<float4> volumeTex : register(t0);
SamplerState volumeSampler : register(s0);
cbuffer Params : register(b1)
{
    float3 camPos;
    float fovTan;
    float3 camFwd;
    float aspect;
    float3 camRight;
    float pad0;
    float3 camUp;
    float pad1;
    uint2 screenSize;
    uint2 pad2;
};

bool IntersectBox(float3 ro, float3 rd, float3 bmin, float3 bmax, out float tN, out float tF)
{
    float3 inv = 1.0 / rd;
    float3 t0 = (bmin - ro) * inv;
    float3 t1 = (bmax - ro) * inv;
    float3 tmin = min(t0, t1), tmax = max(t0, t1);
    tN = max(max(tmin.x, tmin.y), tmin.z);
    tF = min(min(tmax.x, tmax.y), tmax.z);
    return tF > max(tN, 0.0);
}

[numthreads(8, 8, 1)]
void main( uint2 DTid : SV_DispatchThreadID )
{
	float2 ndc = (float2)DTid.xy / (float2)screenSize.xy * 2.0f - 1.0f;
    ndc.y = -ndc.y;

    float3 rayDir = normalize(camFwd + ndc.x * aspect * fovTan * camRight + ndc.y * fovTan * camUp);
    float t = 0.f;
    float dt = 0.02f;
    float4 color = float4(0.f, 0.f, 0.f, 0.f);
    float tN, tF;

	if (IntersectBox(camPos, rayDir, float3(0, 0, 0), float3(1, 1, 1), tN, tF))
	{
		for (int steps = 0; steps < 128; steps++)
		{
			float3 samplePos = camPos + rayDir * t;
			float3 uvw = samplePos + 0.5;
			float4 vol = volumeTex.SampleLevel(volumeSampler, uvw, 0);
            color.rgb += (1.0 - color.rgb) * vol.a * vol.rgb;
            color.a += (1.0 - color.a) * vol.a;
			t += dt;
		}
	}
    OutColor[DTid.xy] = color;
}

