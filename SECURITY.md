# Security Policy

OpenS100 opens files that come from outside: exchange sets, datasets (ISO 8211, GML, HDF5) and
feature and portrayal catalogues, whose Lua and XSLT rules it runs. A defect in how such a file is
read or run is treated as a security defect.

## Supported versions

Security fixes go into the `main` branch and the next release. Use the
[latest release](https://github.com/S-100ExpertTeam/OpenS100/releases/latest).

| Version        | Supported |
| -------------- | --------- |
| 0.2.x          | Yes       |
| 0.1.0 or older | No        |

## Reporting a vulnerability

Please do not open a public issue for a vulnerability.

Report it privately with **Report a vulnerability** on the
[Security tab](https://github.com/S-100ExpertTeam/OpenS100/security) of the repository. Include:

- the version or commit you tested,
- the file or the steps that show the defect (a small dataset or catalogue is best),
- what an attacker gains by it.

You can expect an answer within seven days. When the fix is released we publish an advisory that
names the fixed version and, if you wish, credits you.

## Published vulnerabilities

| CVE | What it was | Affected | Fixed in |
| --- | ----------- | -------- | -------- |
| [CVE-2026-22208](https://nvd.nist.gov/vuln/detail/CVE-2026-22208) | The rules of a portrayal catalogue could reach the Lua standard library (`os`, `io`) and so the operating system. | before 0.2.0 | **0.2.0** |
| [CVE-2026-35001](https://nvd.nist.gov/vuln/detail/CVE-2026-35001) | The S-102 reader multiplied the grid dimensions of a file without a check; a crafted file made it write past a heap buffer. | before 0.1.0 | **0.1.0** |

Notes on the fixes:

- **CVE-2026-22208.** Commit
  [753cf294](https://github.com/S-100ExpertTeam/OpenS100/commit/753cf294434e8d3961f20a567c4d99151e3b530d)
  (in 0.1.0) removed the libraries from the globals of the script. That did not reach
  `package.loaded` and `require`, so 0.1.0 is not a complete fix. From 0.2.0 the session clears the
  modules from the globals, `package.loaded` and `package.preload`, drops the native module loaders
  and the functions that load a chunk, checks that the restriction holds before a catalogue runs,
  and refuses to start otherwise. A unit test asks a session for each of these.
- **CVE-2026-35001.** The reader named in the report (`S102_VG_BathymetryCoverage::Read`) was
  removed in 0.1.0. Its replacement reads the values of a coverage only when their shape in the file
  is the shape of the grid. 0.2.0 adds the same check for the later time groups and the depth levels
  of a coverage, with tests that write such files.
