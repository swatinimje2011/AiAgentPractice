# Job List and Application Agent

Two C++20 programs for Linux:

- `ai_job_agent` adds a job that you found yourself to a numbered list in `job_matches.md`.
- `letter_agent` writes a Motivationsschreiben for one job from that list, with Claude.

## Install (Debian/Ubuntu)

```bash
sudo apt install g++ cmake nlohmann-json3-dev \
  texlive-xetex texlive-latex-extra fonts-liberation
```

`letter_agent` also needs [Claude Code](https://code.claude.com/docs/en/setup), signed in with a Claude subscription. Test it with `claude -p "Hallo"`.

## Build

```bash
cmake -S . -B build && cmake --build build
```

## Run

Run both programs in the project folder.

1. **Add a job.** Find a job in your browser. The program asks for title, company, place and link:
   ```bash
   ./build/ai_job_agent
   ```
2. **Add the job text.** The program names a new file in `jobs_temp_files/`. Open it, paste the text of the job posting under `## Stellenausschreibung` and save.
3. **Write the letter.** Use the number (`Nr.`) of the job:
   ```bash
   ./build/letter_agent 2
   ```
   The program shows the letter first. Type `j` to save, `n` to cancel, or write what should change. Saving replaces `Final/Motivationsschreiben.pdf`.

Each job keeps its number, and a job that is already in the list is not added again.

## Settings

- `config/config.json`: Claude model and effort.
- The CV is read from `Lebenslauf/` and the letter draft from `MotivationSchreiben/`. Their file names are set in `letter_agent.cpp` and `SaveLetter.h`.

## Good to know

- `letter_agent` sends the CV, the letter draft and the job text to Claude.
- Personal files are listed in `.gitignore`. Do not commit them.

## Note: why the programs do not search LinkedIn

Earlier versions requested LinkedIn automatically. This was removed:

- **Limit:** LinkedIn answered the agent's searches with `HTTP 429` (too many requests).
- **Terms:** LinkedIn's [User Agreement](https://www.linkedin.com/legal/user-agreement) (section 8.2) forbids scraping and "bots or other unauthorized automated methods".
- **No official way:** LinkedIn's [Talent APIs](https://learn.microsoft.com/en-us/linkedin/talent) list no job search. The [Job Posting API](https://learn.microsoft.com/en-us/linkedin/talent/job-postings/api/overview) only publishes jobs, and only for approved partners.
- **No job text:** the search results contained only title, company, place and link. A good letter needs the full job posting.

So you search on the website yourself and add the jobs you like.
