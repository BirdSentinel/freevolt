# Network dependencies

Fetched by `tools/fetch-network-deps.ps1`; source checkouts and build products are ignored by Git.

| Component | Pinned revision | License/notice |
|---|---|---|
| [Valve GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets) | `d534c19aa760df3fb75fd20db13ba1932b8a5463` | [BSD-3-Clause](GameNetworkingSockets-LICENSE.txt) |
| [Protocol Buffers](https://github.com/protocolbuffers/protobuf) v21.12 | `f0dc78d7e6e331b8c6bb2d5283e06aa26883ca7c` | [BSD notice](protobuf-LICENSE.txt) |
| SHA1 implementation bundled in GNS | same GNS revision | [Jouni Malinen BSD notice](sha1-wpa-NOTICE.txt) |
| curve25519-donna / ed25519-donna bundled in GNS | same GNS revision | Andrew Moon's reference implementations; public domain/MIT. See source notices in `GameNetworkingSockets/src/external/`. |
| [libjuice](https://github.com/paullouisageneau/libjuice), **test fixture only** | `6f37177dc2018ec3c945566c2144a78b081d10f3` | MPL-2.0; not linked into the game. Source fetched into `build/libjuice` by `tools/test-network-turn.ps1`. |

The game links GNS and protobuf statically. Its encryption backend uses Windows BCrypt and the bundled reference 25519 implementation; SteamWebRTC, Steamworks and OpenSSL are not dependencies of this build. Keep these notices with binary distributions.
