# Security

Report a vulnerability in private: [Security, Report a vulnerability](https://github.com/molostovvs/boardmarked/security/advisories/new).
Please do not open an issue for it. Only the latest release gets fixes.

A scene from a stranger is code that runs on your graphics card. boardmarked checks it before it runs: a scene must not reach files
outside of its directory, fill the memory, or stop the desktop. When a scene can do one of these, that is a vulnerability.

You can check that a download comes from this repository, with the [GitHub CLI](https://cli.github.com):

```sh
gh release verify-asset vVERSION FILE -R molostovvs/boardmarked
```
