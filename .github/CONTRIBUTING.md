# Reporting issues in FrameWork

[Open an issue](https://github.com/ZoliSoft/FrameWork/issues/new/choose) · [Search existing issues](https://github.com/ZoliSoft/FrameWork/issues?q=is%3Aissue) · [User Guide](../docs/User_Guide.md) · [Release notes](../docs/RELEASE_NOTES.md)

## What to put in a ticket

Search open and closed issues first. If there’s already a report, a comment with your version, platform, or a new reproduction detail helps me see how widespread it is. Open one ticket per problem and use a title that names the symptom and where it happens. For example, **Windows PC App hangs after approving Pair New Host** gives me a place to start.

- **Bug report.** Give the exact versions from **Updates**, the shortest steps you know, what you expected, and what happened. Include the exact error text, how often it happens, and what it stops you from doing. If you’re unsure how you got there, say so. For a regression, name the last version that worked if you know it.
- **Feature request.** Describe what you’re trying to do, how often you need it, and what gets in your way today. If you have multiple ideas, start with the outcome that would help the most.
- **Confusing UI or documentation.** Name the screen, setting, or instruction, where you looked first, and what you expected to find. Reports about unclear setup and hard-to-find controls are welcome.

## Logs and system details

Include the PC operating system and whether the problem happened in the PC App, on the Frame, or between the two. SteamOS and SteamVR versions and whether you were streaming are useful for headset and Monitors issues.

- **Utilities → Pull Logs** collects the PC and Frame logs in a ZIP. Share a short excerpt around the failure and note when it happened. If a Windows installer fails before the PC App opens, look for `Setup Log *.txt` in `%TEMP%`.
- Screenshots and short clips help when the problem is visual. Review all text and attachments before posting - issues are public, so anyone can see them. Remove passwords, GitHub tokens, pairing files, private paths, IP addresses, and personal details. Configuration backups can contain private information, so share relevant settings as text.

## What to expect from me

I’m the only person developing, testing, and maintaining FrameWork. I aim for a first review within **48 hours** when I’m available. The first reply might ask for details, confirm the issue, or share a workaround. Reproducing a report can take longer, especially when it needs a particular Windows, Linux, SteamOS, or SteamVR setup.

I aim to ship fixes every **one to two weeks** when they're ready and tested - to the **Beta** channel first, then to **Stable** once they've held up. I prioritize serious regressions and blocked workflows, and use recurring requests to help decide which features to build. I’ll name the version containing a fix when it ships. If a report has gone quiet for several days or still reproduces on a newer build, follow up on the same issue with the version you tried.

## Security problems

If you find a security problem - for example something that lets another device on the network control a Frame or a PC - please don't open a public issue. Report it privately instead. [Security policy](SECURITY.md)

## How I triage issues

I use the issue’s impact to assign a priority. Describe what you were trying to do and whether a workaround helped.

| Priority | Meaning |
| --- | --- |
| `P0` | Data loss, a repeated crash at launch, or a problem that prevents you from using FrameWork. |
| `P1` | A core workflow is broken and there’s no workable alternative. |
| `P2` | A feature behaves incorrectly and there’s a workaround. |
| `P3` | Cosmetic issue, minor friction, or a nice-to-have improvement. |

The forms apply a type label (`bug`, `enhancement`, or `confusion`) and `needs-triage`. As I review, I can mark an issue `needs-info` while waiting for details, `confirmed` once verified, or `fixed-in-next-build` once the fix is in the code and awaiting a release. I close fixed reports with the version that shipped the fix. Platform and area labels help group related reports.

[New reports](https://github.com/ZoliSoft/FrameWork/issues?q=is%3Aissue+is%3Aopen+label%3Aneeds-triage) · [Waiting for details](https://github.com/ZoliSoft/FrameWork/issues?q=is%3Aissue+is%3Aopen+label%3Aneeds-info) · [Fixed and awaiting release](https://github.com/ZoliSoft/FrameWork/issues?q=is%3Aissue+is%3Aopen+label%3Afixed-in-next-build)
