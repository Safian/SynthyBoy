# AI Design Assistant verification

Use [Skin Studio development checks](../AGENTS.md). `test_skin_studio_ai.py` checks the registry, context, bounded drafts, stale revisions and preservation of non-edited data. `ai_provider_test.dart` covers trusted origins and client request behavior. Review layout usefulness with the actual [fixture preview](preview.md#preview), and assess binding and ownership failures before visual preference.

Provider tests use fixtures. Desktop runtime, a live endpoint and the MPC are separate verification targets. A fixture result does not authorize network requests or installation.
