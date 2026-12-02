# Benchmark Styles & Contribution Guide

## Benchmark Template

> **Environment:** `<CPU>` / `<RAM>` / `<OS>` / `<COMPILER>`  
> **Build Command:** `cmake --build cmake-build --config Release`  
> **Date:** `YYYY-MM-DD`

Every benchmark submission must include:
- Executed source code (or generator script)
- Compilation breakdown (`bolt time <file>`)
- Bolt Virtual Machine (BVM) execution time

*> **Note:** BVM execution time is omitted for benchmarks containing `read` to exclude interactive I/O wait times.*

---

### Summary

| Benchmark | Lines | Total Compile Time | Throughput | BVM Execution |
| :--- | :---: | :---: | :---: | :---: |
| **1. Output** | 6 | 0.0374 ms | ~160k LOC/s | 0.0790 ms |
| **2. IO & Mutation** | 12 | 0.0326 ms | ~368k LOC/s | *N/A (`read`)* |
| **3. Arithmetic** | 7 | 0.0656 ms | ~107k LOC/s | 0.0765 ms |
| **4. Mixed String Pool** | 20 | 0.0411 ms | ~487k LOC/s | *N/A (`read`)* |
| **5. 5,000-Line Stress** | 4,999 | 3.0280 ms | **~1.65M LOC/s** | 0.0685 ms |
| **6. 1,000 If-Else Stress** | 2,001 | 2.0908 ms | ~957k LOC/s | 0.0203 ms |
| **7. Fixed-Domain Sorter** | 707 | 0.3148 ms | **~2.25M LOC/s** | 0.0499 ms |

---

### Benchmark M: `<Name>`

**Input**
```bolt
<bolt code>
```

**Compilation**
```text
<bolt time results>
```

**BVM Execution**
```text
<bvm time>
```

---

### Benchmark N: `<Name>` (Generated)
`<Brief description of what the generator tests>`

**Bash Generator**
```bash
<bash generator>
```

**PowerShell Generator**
```powershell
<ps generator>
```

**Compilation**
```text
<bolt time results>
```

**BVM Execution**
```text
<bvm time>
```

---

## FAQ

### Can I add more benchmarks?
Yes! Feel free to add custom benchmarks to your file. Just remember to update the **Summary** table at the top accordingly.

### What if my exact environment already exists?
You have two options:
1. **Append:** Add new benchmarks to the existing file, noting what changed in parentheses (e.g., `(Updated 2026-12-02, 32GB RAM)`).
2. **Update:** Re-run the existing benchmarks and update the outdated metrics directly.

### How should I name OS, CPUs, and Compilers?
Keep identifiers uppercase and concise. If a name exceeds 6 characters, truncate it to the first 6 letters (e.g., `SLACKWARE` $\rightarrow$ `SLACKW`).

* **OS:** `WIN11`, `WIN10`, `MAC15`, `MAC26`, `ARCH`, `UBUNTU`, `KALI`, `SLACKW`
* **CPU:** Use the short series or model name (e.g., `I5`, `I7-13700K`, `R7-5800X`, `M1`, `M3PRO`)
* **Compiler:** `MSVC`, `GCC`, `CLANG`, `APPLE`

---

## How to Contribute

Want to share how Bolt performs on your machine?

1. Create a `benchmark/` folder in the root directory (if it doesn't exist yet).
2. Build Bolt in **Release** mode and run the exact same benchmark suite.
3. Copy the template above and fill in your environment details, date, and timings.
4. Name your file `<OS>-<CPU>-<COMPILER>.md` (for example: `WIN11-I5-MSVC.md`).
5. Open a Pull Request!

> **Important:** Check existing files in `benchmark/` before submitting. Follow established naming conventions and update an existing file rather than creating a duplicate for the same hardware/OS/compiler combination.
