import { defineConfig } from 'vitepress'

export default defineConfig({
  base: "/glue/",
  title: "Glue Lang",
  description: "Documentation for Glue, a minimalist, procedural programming language",
  lang: 'en-US',

  themeConfig: {
    nav: [
      { text: 'Home', link: '/' },
      { text: 'Guide', link: '/guide/getting-started' },
      { text: 'Architecture', link: '/internals/compiler-architecture' },
      { text: 'Examples', link: '/examples/code-samples' }
    ],

    sidebar: {
      '/guide/': [
        {
          text: 'Language Guide',
          items: [
            { text: 'Getting Started & Installation', link: '/guide/getting-started' },
            { text: 'Run a Prebuilt Package', link: '/guide/precompiled-binaries' },
            { text: 'Types & Mutability', link: '/guide/syntax-and-types' },
            { text: 'Control Flow & Conditions', link: '/guide/control-flow' },
            { text: 'Arrays', link: '/guide/arrays' },
            { text: 'Functions', link: '/guide/functions' },
            { text: 'Input & Output', link: '/guide/io' },
            { text: 'Imports', link: '/guide/imports' },
            { text: 'Core Library', link: '/guide/core-library' },
            { text: 'String Library', link: '/guide/str-library' },
            { text: 'Null Safety & Type Narrowing', link: '/guide/null-safety' },
            { text: 'Pointers', link: '/guide/pointers' },
            { text: 'Memory Management', link: '/guide/alloc' },
            { text: 'C Interoperability', link: '/guide/c-abi' }
          ]
        }
      ],
      '/internals/': [
        {
          text: 'Compiler Internals',
          items: [
            { text: 'Architecture & LLVM Pipeline', link: '/internals/compiler-architecture' }
          ]
        }
      ],
      '/examples/': [
        {
          text: 'Code Samples',
          items: [
            { text: 'Sample Programs', link: '/examples/code-samples' }
          ]
        }
      ]
    },

    socialLinks: [
      { icon: 'github', link: 'https://github.com/glueeeeed/Glue' }
    ],

    footer: {
      message: ' Created with ❤ by Glueeed\n' +
          '\n',
      copyright: 'Copyright © 2026 Glueeed'
    },

    search: {
      provider: 'local'
    }
  }
})
