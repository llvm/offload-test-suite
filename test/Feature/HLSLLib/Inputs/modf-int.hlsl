typedef vector<SIGNED, 2> Signed2;
typedef vector<SIGNED, 3> Signed3;
typedef vector<SIGNED, 4> Signed4;
typedef vector<UNSIGNED, 2> Unsigned2;
typedef vector<UNSIGNED, 3> Unsigned3;
typedef vector<UNSIGNED, 4> Unsigned4;

StructuredBuffer<Signed4> SignedIn : register(t0);
StructuredBuffer<Unsigned4> UnsignedIn : register(t1);
RWStructuredBuffer<Signed4> SignedOut : register(u2);
RWStructuredBuffer<Signed4> SignedWhole : register(u3);
RWStructuredBuffer<Unsigned4> UnsignedOut : register(u4);
RWStructuredBuffer<Unsigned4> UnsignedWhole : register(u5);

[numthreads(1,1,1)]
void main() {
  Signed4 S4;
  SignedOut[0] = modf(SignedIn[0], S4);
  SignedWhole[0] = S4;
  Signed3 S3;
  SIGNED S1;
  SignedOut[1] = Signed4(modf(SignedIn[1].xyz, S3),
                         modf(SignedIn[1].w, S1));
  SignedWhole[1] = Signed4(S3, S1);
  Signed2 S2A, S2B;
  SignedOut[2] = Signed4(modf(SignedIn[2].xy, S2A),
                         modf(SignedIn[2].zw, S2B));
  SignedWhole[2] = Signed4(S2A, S2B);

  Unsigned4 U4;
  UnsignedOut[0] = modf(UnsignedIn[0], U4);
  UnsignedWhole[0] = U4;
  Unsigned3 U3;
  UNSIGNED U1;
  UnsignedOut[1] = Unsigned4(modf(UnsignedIn[1].xyz, U3),
                             modf(UnsignedIn[1].w, U1));
  UnsignedWhole[1] = Unsigned4(U3, U1);
  Unsigned2 U2A, U2B;
  UnsignedOut[2] = Unsigned4(modf(UnsignedIn[2].xy, U2A),
                             modf(UnsignedIn[2].zw, U2B));
  UnsignedWhole[2] = Unsigned4(U2A, U2B);
}
