---
title: Why DEATH
author: Peter
date: 2026-01-15
keywords: DEATH, web framework, static site generator, LLVM, Rust alternative, Ruby syntax
canonical: https://death.example.com/
og_image: https://death.example.com/assets/og-home.png

---

# Why DEATH

WordPress powers forty-one percent of the web. It also powers forty-one percent of the web's attack surface. Thirty to fifty plugins per site, each with its own update cadence, each with its own security history.

Jekyll is native to GitHub Pages and slower than Hugo on large sites. Its toolchain is a Ruby install. It has no admin UI.

Astro is the rising star. It rewrote its compiler in Rust. It still asks you to choose a headless CMS, a deployment target, and a component model before you publish your first post.

DEATH compresses the entire chain — create, write, compile, deploy — into one command. The output is a single binary or a static directory. No runtime dependencies. No plugin ecosystem. No database server.

## What DEATH refuses to do

**No plugin ecosystem.** A plugin ecosystem is a supply chain. A supply chain is an attack surface. If you need a feature, write it.

**No database-first CMS.** WordPress is database-driven; every page request needs PHP and MySQL. DEATH defaults to compile-time static generation, with SQLite optional for dynamic routes.

**No "all sites."** DEATH targets personal sites, blogs, small business sites, and documentation. It is not for e-commerce, user registration, or complex permission systems.

## The comparison

- **Rails** — interpreted, GC'd, multi-process deployment
- **Go** — compiled, GC'd, single binary
- **Rust** — compiled, no GC, single binary, steep syntax
- **DEATH** — compiled, no GC, single binary, Ruby-like syntax

You are not choosing a framework. You are choosing to stop.

[Back to home](/) · [Manifesto](/manifesto)
