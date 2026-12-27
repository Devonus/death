---
title: Home
description: DEATH compiles Markdown, templates, assets, and routes into a single native binary. No runtime, no GC, no plugin ecosystem.
author: Peter
date: 2026-01-15
keywords: DEATH, web framework, static site generator, LLVM, Rust alternative, Ruby syntax
canonical: https://death.example.com/
og_image: https://death.example.com/assets/og-home.png
homepage_image: "/assets/DEATH.jpeg"
---


# DEATH

Your stack is a corpse. It has been dead for years. You just keep dressing it up and calling it production.

Rails. WordPress. Jekyll. Astro. Every one of them ships a runtime, a dependency tree, a deployment ritual. Every one of them asks you to trust a process you did not write.

DEATH does not ask.

> One source file. One compiler. One binary. No interpreter. No garbage collector. No plugin ecosystem. No `assets:precompile`. No Puma. No Nginx. No apologies.

## Compile

Markdown, templates, assets, and routes are resolved at build time. The binary contains the final HTML as a string constant. There is nothing left to parse at runtime.

## Deploy

`scp death server && ./death`. That is the entire deployment pipeline. No container. No orchestrator. No YAML. No blue-green. No rollback ritual. Copy the file. Run it. It is alive.

## Die

When a request ends, its arena is freed. No GC pause. No reference counting. No leak. Memory is born with the request that needed it and dies before the handler returns.

## The old web is dead

It died the moment we decided a website needed forty plugins, a database server, a caching layer, and a build pipeline just to serve a paragraph of text.

We are not here to resurrect it. We are here to bury it properly.

[Why DEATH](/why) · [Manifesto](/manifesto)
