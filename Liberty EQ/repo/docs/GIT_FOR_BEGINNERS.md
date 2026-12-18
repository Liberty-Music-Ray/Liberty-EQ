# Git for beginners

You do not need Git to use Liberty EQ. You can click the green **Code** button on the GitHub page and choose **Download ZIP**. But Git is how most software projects are shared, and learning the basics is a useful skill for any producer who likes to tinker. This page gets you from nothing to having this project on your computer.

## What is Git?

Git is a free tool that keeps track of changes to a folder of files. GitHub is a website that stores Git projects online. "Cloning" a project means making a copy of it on your computer that Git can keep up to date.

## 1. Install Git (Windows)

1. Go to <https://git-scm.com/download/win>. The download starts by itself. (The full page is <https://git-scm.com/install/windows>, which also lists a portable version and an ARM64 version.)
2. Run the installer. The default choices are fine. Keep clicking Next, then Install.
3. Close and reopen PowerShell so it can find Git.

Already comfortable with the command line? You can also run `winget install --id Git.Git -e --source winget`.

Check that it worked. Open PowerShell (press the Windows key, type `PowerShell`, press Enter) and type:

```
git --version
```

You should see a version number such as `git version 2.56.1.windows.1`. If you see an error instead, close PowerShell, open it again and retry. If it still fails, restart your computer.

## 2. Get the whole project

In PowerShell, go to a folder you want to keep it in, for example your Documents folder, and clone:

```
cd $HOME\Documents
git clone https://github.com/Liberty-Music-Ray/Liberty-EQ.git
```

A new folder called `Liberty-EQ` appears. Open it in File Explorer. The plugin is in `Liberty EQ\VST`.

## 3. Get only the plugin (smaller download)

This downloads just the `Liberty EQ/VST` folder and skips the source code:

```
cd $HOME\Documents
git clone --filter=blob:none --sparse https://github.com/Liberty-Music-Ray/Liberty-EQ.git
cd Liberty-EQ
git sparse-checkout set "Liberty EQ/VST"
```

This needs Git 2.25 or newer, which any recent installer is. Then follow `INSTALL.txt` in that folder.

## 4. Get updates later

When a new version is published, go into the project folder and run:

```
cd $HOME\Documents\Liberty-EQ
git pull
```

Git downloads only what changed.

## 5. Make your own fork

If you want to change the plugin and share your version:

1. Sign in to GitHub (a free account is enough) and click **Fork** at the top right of the project page. That makes your own copy online.
2. Clone **your** copy with the same `git clone` command, using your own address.
3. Make your changes, then follow the rules in [BUILDING.md](BUILDING.md), "Forking". The short version: keep the `NOTICE` file, link back to the original project, and rename your plugin.

## Words you will see

| Word | Meaning |
|------|---------|
| Repository (repo) | A project folder that Git tracks. |
| Clone | Copy a repository from GitHub to your computer. |
| Commit | A saved set of changes, with a message. |
| Pull | Download new changes from GitHub. |
| Push | Upload your changes to GitHub. |
| Fork | Your own online copy of someone else's project. |

## Learn more

The official free book, Pro Git, is at <https://git-scm.com/book>. The first chapters are written for beginners.
