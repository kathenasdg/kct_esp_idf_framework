<!--
File: workflow.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Workflow

Workflow for the project is in its infancy and will change in time.

Our framework uses [git](https://git-scm.com) to aid development and this is provided free of charge by [GitHub](https://github.com) and is located at the following link [KCT Framework](https://github.com/kathenasdg/kct_esp_idf_framework).

## Development cycle

- Each contributor clones the repository.
- Each contributor branches from the `primary_development` branch, naming the created branch whatever they wish.
- Changes are submitted via Pull Request (PR) for hopeful inclusion into the `primary_development' branch.
- Periodically, review will see Pull Requests (PRs) inspected and merged into the `primary_development` if technically ready and of the correct overall quality. If a Pull Request (PR) is rejected, a reason will be given, but read nothing into a Pull Request (PR) rejection. You may be asked to make specific change or changes; or be asked to extend your submission in a particular way.
- Periodically, the `primary_development` branch will be frozen with no chnages being allowed. Testing will commence on the branch and when all criteria met, the `primary_development` branch will be merged into the 'production', the default branch.

`Note:` I hope to be able to change `periodically` into a regular schedule sooner rather than later.

I chose this flow because I have always thought it to be sensible. It also means that if someone really eager hurridly does a `git clone` then builds our framework, they are getting the production ready code and not a development branch that could be broken.

Regards

Phil

## Helping the development effort

Please consider donating to the developer via the image link below.

[![Buy Me A Coffee](buy_me_a_coffee.png)](https://buymeacoffee.com/kathenasorg)

<!-- End of file. -->
