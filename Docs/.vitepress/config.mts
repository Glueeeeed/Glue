import { defineConfig } from 'vitepress'

export default defineConfig({
  base: "/glue/",
  title: "Glue Lang",
  description: "Documentation for Glue, a minimalist, procedural programming language",
  lang: 'en-US',

  themeConfig: {
    nav: [
      { text: 'Home', link: '/glue' },
      { text: 'Guide', link: '/glue/guide/getting-started' },
      { text: 'Architecture', link: '/glue/internals/compiler-architecture' },
      { text: 'Examples', link: '/glue/examples/code-samples' }
    ],

    sidebar: {
      '/guide/': [
        {
          text: 'Language Guide',
          items: [
            { text: 'Getting Started & Installation', link: '/glue/guide/getting-started' },
            { text: 'Syntax, Types & Mutability', link: '/glue/guide/syntax-and-types' },
            { text: 'Control Flow & Conditions', link: '/glue/guide/control-flow' },
            { text: 'Arrays', link: '/glue/guide/arrays' },
            { text: 'Functions', link: '/glue/guide/functions' },
            { text: 'Input & Output', link: '/glue/guide/io' },
            { text: 'Imports', link: '/glue/guide/imports' },
            { text: 'Core Library', link: '/glue/guide/core-library' },
            { text: 'Null Safety & Type Narrowing', link: '/glue/guide/null-safety' }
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
